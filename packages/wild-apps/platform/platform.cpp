#include "platform.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QThread>
#include <QtEndian>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <thread>

namespace {

// A connection to the broker socket, or -1.
int connectBroker()
{
    const QByteArray path = qgetenv("WILD_BROKER");
    if (path.isEmpty()) {
        return -1;
    }
    const int s = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    ::strncpy(addr.sun_path, path.constData(), sizeof(addr.sun_path) - 1);
    if (s < 0 || ::connect(s, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        if (s >= 0) {
            ::close(s);
        }
        return -1;
    }
    return s;
}

// Blocking round trip to the broker socket; returns the reply line and
// the descriptors passed with it.
QJsonObject roundTrip(const QJsonObject &request, QList<int> *fds)
{
    const QByteArray path = qgetenv("WILD_BROKER");
    if (path.isEmpty()) {
        return {{"ok", false}, {"error", "not-sandboxed"}, {"answer", "deny"}};
    }
    const int s = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    ::strncpy(addr.sun_path, path.constData(), sizeof(addr.sun_path) - 1);
    if (s < 0 || ::connect(s, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        if (s >= 0) {
            ::close(s);
        }
        return {{"ok", false}, {"error", "failed"}, {"answer", "deny"}};
    }
    const QByteArray line = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
    ::send(s, line.constData(), size_t(line.size()), MSG_NOSIGNAL);

    QByteArray reply;
    while (!reply.contains('\n')) {
        char buf[4096];
        alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int) * 32)] = {};
        iovec iov{buf, sizeof(buf)};
        msghdr msg{};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = control;
        msg.msg_controllen = sizeof(control);
        const ssize_t n = ::recvmsg(s, &msg, MSG_CMSG_CLOEXEC);
        if (n <= 0) {
            break;
        }
        for (cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
            if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) {
                const int count = int((c->cmsg_len - CMSG_LEN(0)) / sizeof(int));
                for (int i = 0; i < count; i++) {
                    int fd;
                    memcpy(&fd, CMSG_DATA(c) + i * sizeof(int), sizeof(int));
                    fds->append(fd);
                }
            }
        }
        reply.append(buf, int(n));
    }
    ::close(s);
    return QJsonDocument::fromJson(reply.left(reply.indexOf('\n'))).object();
}

} // namespace

void brokerCallFds(QObject *context, const QJsonObject &request,
                   const std::function<void(const QJsonObject &, const QList<int> &)> &done)
{
    QPointer<QObject> guard(context);
    std::thread([guard, request, done] {
        QList<int> fds;
        const QJsonObject reply = roundTrip(request, &fds);
        auto closeAll = [](const QList<int> &list) {
            for (int fd : list) {
                ::close(fd);
            }
        };
        if (!guard) {
            closeAll(fds);
            return;
        }
        QMetaObject::invokeMethod(guard.data(), [guard, done, reply, fds, closeAll] {
            if (guard) {
                done(reply, fds);
            } else {
                closeAll(fds);
            }
        }, Qt::QueuedConnection);
    }).detach();
}

void brokerCall(QObject *context, const QJsonObject &request,
                const std::function<void(const QJsonObject &, int)> &done)
{
    brokerCallFds(context, request, [done](const QJsonObject &reply, const QList<int> &fds) {
        for (qsizetype i = 1; i < fds.size(); i++) {
            ::close(fds.at(i));
        }
        done(reply, fds.value(0, -1));
    });
}

QString Platform::appId() const
{
    return qEnvironmentVariable("WILD_APP_ID");
}

int Platform::level() const
{
    return qEnvironmentVariableIntValue("WILD_PLATFORM_LEVEL");
}

bool Platform::sandboxed() const
{
    return qEnvironmentVariableIsSet("WILD_BROKER");
}

void Platform::request(const QString &resource, const QString &reason)
{
    brokerCall(this, {{"op", "request"}, {"resource", resource}, {"reason", reason}},
               [this, resource](const QJsonObject &r, int) {
                   emit answered(resource, r.value("answer").toString("deny"));
               });
}

Microphone::~Microphone()
{
    stop();
}

void Microphone::start(const QString &fileName, const QString &reason)
{
    if (recording() || m_starting) {
        return;
    }
    m_starting = true;
    m_error.clear();
    emit changed();
    brokerCall(this, {{"op", "microphone"}, {"reason", reason}}, [this, fileName](const QJsonObject &r, int fd) {
        m_starting = false;
        if (!r.value("ok").toBool() || fd < 0) {
            m_error = r.value("error").toString("failed");
            emit changed();
            return;
        }
        QDir().mkpath(QFileInfo(QDir::home().filePath(fileName)).absolutePath());
        m_file.setFileName(QDir::home().filePath(fileName));
        if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            ::close(fd);
            m_error = QStringLiteral("failed");
            emit changed();
            return;
        }
        m_bytes = 0;
        writeHeader();
        m_fd = fd;
        m_notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
        connect(m_notifier, &QSocketNotifier::activated, this, &Microphone::readSome);
        emit changed();
    });
}

void Microphone::readSome()
{
    char buf[16384];
    const ssize_t n = ::read(m_fd, buf, sizeof(buf));
    if (n <= 0) {
        stop();
        return;
    }
    m_file.write(buf, n);
    m_bytes += n;
    emit changed();
}

// 44-byte RIFF header for 16-bit mono 48 kHz; the sizes are filled in on stop.
void Microphone::writeHeader()
{
    QByteArray h;
    auto u32 = [&h](quint32 v) { const quint32 le = qToLittleEndian(v); h.append(reinterpret_cast<const char *>(&le), 4); };
    auto u16 = [&h](quint16 v) { const quint16 le = qToLittleEndian(v); h.append(reinterpret_cast<const char *>(&le), 2); };
    h.append("RIFF");
    u32(quint32(36 + m_bytes));
    h.append("WAVEfmt ");
    u32(16);
    u16(1);
    u16(1);
    u32(48000);
    u32(96000);
    u16(2);
    u16(16);
    h.append("data");
    u32(quint32(m_bytes));
    m_file.seek(0);
    m_file.write(h);
}

void Microphone::stop()
{
    if (!m_notifier) {
        return;
    }
    delete m_notifier;
    m_notifier = nullptr;
    ::close(m_fd);
    m_fd = -1;
    writeHeader();
    m_file.close();
    emit changed();
    emit finished(m_file.fileName());
}

void Location::request(const QString &reason)
{
    if (m_busy) {
        return;
    }
    m_busy = true;
    emit changed();
    brokerCall(this, {{"op", "location"}, {"reason", reason}}, [this](const QJsonObject &r, int) {
        m_busy = false;
        emit changed();
        if (r.value("ok").toBool()) {
            emit located(r.value("latitude").toDouble(), r.value("longitude").toDouble(),
                         r.value("accuracy").toDouble());
        } else {
            emit failed(r.value("error").toString("failed"));
        }
    });
}

FilePicker::~FilePicker()
{
    release();
}

void FilePicker::release()
{
    for (int fd : std::as_const(m_fds)) {
        ::close(fd);
    }
    m_fds.clear();
}

void FilePicker::open(const QVariantMap &options)
{
    if (m_busy) {
        return;
    }
    m_busy = true;
    emit changed();
    QJsonObject req = QJsonObject::fromVariantMap(options);
    req.insert("op", "pick");
    brokerCallFds(this, req, [this](const QJsonObject &r, const QList<int> &fds) {
        m_busy = false;
        emit changed();
        if (!r.value("ok").toBool() || fds.isEmpty()) {
            for (int fd : fds) {
                ::close(fd);
            }
            emit failed(r.value("error").toString("failed"));
            return;
        }
        QStringList urls;
        QStringList names;
        const QJsonArray given = r.value("names").toArray();
        for (qsizetype i = 0; i < fds.size(); i++) {
            m_fds << fds.at(i);
            urls << QStringLiteral("file:///proc/self/fd/%1").arg(fds.at(i));
            names << given.at(i).toString();
        }
        emit picked(urls, names, r.value("kept").toBool());
    });
}

void Platform::startReceiver()
{
    brokerCall(this, {{"op", "background"}}, [this](const QJsonObject &r, int) {
        emit receiverStarted(r.value("ok").toBool());
    });
}

Location::~Location()
{
    stop();
}

void Location::watch(const QString &reason, int intervalMs, const QString &accuracy)
{
    stop();
    const int s = connectBroker();
    if (s < 0) {
        emit failed(qEnvironmentVariableIsSet("WILD_BROKER") ? QStringLiteral("failed") : QStringLiteral("not-sandboxed"));
        return;
    }
    const QByteArray line = QJsonDocument(QJsonObject{{"op", "location-watch"}, {"reason", reason},
                                                      {"interval", intervalMs}, {"accuracy", accuracy}})
                                .toJson(QJsonDocument::Compact) + '\n';
    ::send(s, line.constData(), size_t(line.size()), MSG_NOSIGNAL);
    m_watchFd = s;
    emit changed();
    QPointer<Location> guard(this);
    // The socket stays open for the watch; this thread reads it until the
    // broker or stop() ends it, and owns closing it.
    std::thread([guard, s] {
        QByteArray buffer;
        char chunk[4096];
        for (;;) {
            const ssize_t n = ::recv(s, chunk, sizeof(chunk), 0);
            if (n <= 0) {
                break;
            }
            buffer.append(chunk, int(n));
            qsizetype nl;
            while ((nl = buffer.indexOf('\n')) >= 0) {
                const QJsonObject o = QJsonDocument::fromJson(buffer.left(nl)).object();
                buffer.remove(0, nl + 1);
                QMetaObject::invokeMethod(qApp, [guard, o, s] {
                    if (!guard || guard->m_watchFd != s) {
                        return;
                    }
                    if (!o.value("ok").toBool()) {
                        emit guard->failed(o.value("error").toString("failed"));
                    } else if (o.value("event").toString() == u"location") {
                        const double lat = o.value("latitude").toDouble();
                        const double lon = o.value("longitude").toDouble();
                        const double acc = o.value("accuracy").toDouble();
                        emit guard->updated(lat, lon, acc, o.value("speed").toDouble(-1), o.value("heading").toDouble(-1));
                        emit guard->located(lat, lon, acc);
                    }
                }, Qt::QueuedConnection);
            }
        }
        ::close(s);
        QMetaObject::invokeMethod(qApp, [guard, s] {
            if (guard && guard->m_watchFd == s) {
                guard->m_watchFd = -1;
                emit guard->changed();
            }
        }, Qt::QueuedConnection);
    }).detach();
}

void Location::stop()
{
    if (m_watchFd >= 0) {
        // Wakes the reading thread, which closes the socket; the broker
        // sees it close and stops the GeoClue client.
        ::shutdown(m_watchFd, SHUT_RDWR);
        m_watchFd = -1;
        emit changed();
    }
}

void Speech::say(const QString &text, const QString &locale, bool important, int rate)
{
    brokerCall(this, {{"op", "speak"}, {"text", text}, {"locale", locale}, {"important", important}, {"rate", rate}},
               [this](const QJsonObject &r, int) {
                   if (!r.value("ok").toBool()) {
                       emit failed(r.value("error").toString("failed"));
                   }
               });
}

void Speech::stop()
{
    brokerCall(this, {{"op", "speak-stop"}}, [](const QJsonObject &, int) {});
}
