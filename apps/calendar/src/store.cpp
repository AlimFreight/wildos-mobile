// SPDX-License-Identifier: GPL-3.0-or-later
#include "store.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace
{

int connectBroker()
{
    const QByteArray path = qgetenv("WILD_BROKER");
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (path.isEmpty() || size_t(path.size()) >= sizeof(addr.sun_path)) {
        return -1;
    }
    memcpy(addr.sun_path, path.constData(), size_t(path.size()));
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd >= 0 && ::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

bool sendLine(int fd, const QJsonObject &o)
{
    const QByteArray line = QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
    return ::send(fd, line.constData(), size_t(line.size()), MSG_NOSIGNAL) == line.size();
}

// One line, or empty when the broker went away.
QByteArray readLine(int fd, QByteArray *buffer)
{
    while (!buffer->contains('\n')) {
        char buf[8192];
        const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) {
            return {};
        }
        buffer->append(buf, n);
    }
    const int nl = buffer->indexOf('\n');
    const QByteArray line = buffer->left(nl);
    buffer->remove(0, nl + 1);
    return line;
}

QString downloads()
{
    return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
}

}

Store::Store(QObject *parent) : QObject(parent)
{
    if (qEnvironmentVariableIsEmpty("WILD_BROKER")) {
        setAccess(QStringLiteral("unavailable"));
    }
}

void Store::setAccess(const QString &a)
{
    if (a != m_access) {
        m_access = a;
        emit accessChanged();
    }
    if (a == u"allowed" && !m_watching) {
        startWatch();
    }
}

void Store::call(const QString &method, const QVariantMap &args, const QJSValue &done)
{
    const QJsonObject req{{"op", "pim"}, {"scope", "calendar"}, {"method", method},
                          {"args", QJsonObject::fromVariantMap(args)},
                          {"reason", tr("It asked because you opened Calendar.")}};
    QPointer<Store> guard(this);
    // The broker may be showing the person the permission prompt, which can
    // take a while, so the round trip runs on a thread of its own.
    QThread *t = QThread::create([req, guard, done] {
        QJsonObject reply{{"ok", false}, {"error", "unavailable"}};
        const int fd = connectBroker();
        if (fd >= 0) {
            QByteArray buffer;
            if (sendLine(fd, req)) {
                const QJsonObject o = QJsonDocument::fromJson(readLine(fd, &buffer)).object();
                if (!o.isEmpty()) {
                    reply = o;
                }
            }
            ::close(fd);
        }
        if (!guard) {
            return;
        }
        QMetaObject::invokeMethod(guard, [guard, reply, done] {
            const QString error = reply.value("error").toString();
            if (reply.value("ok").toBool()) {
                guard->setAccess(QStringLiteral("allowed"));
            } else if (error == u"denied") {
                guard->setAccess(QStringLiteral("denied"));
            } else if (error == u"unavailable") {
                guard->setAccess(QStringLiteral("unavailable"));
            }
            if (done.isCallable()) {
                QJSEngine *engine = qjsEngine(guard);
                if (engine) {
                    QJSValue(done).call({engine->toScriptValue(reply.toVariantMap())});
                }
            }
        }, Qt::QueuedConnection);
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

void Store::startWatch()
{
    m_watching = true;
    QPointer<Store> guard(this);
    QThread *t = QThread::create([guard] {
        const int fd = connectBroker();
        if (fd < 0) {
            return;
        }
        QByteArray buffer;
        if (!sendLine(fd, {{"op", "pim"}, {"scope", "calendar"}, {"method", "watch"}})) {
            ::close(fd);
            return;
        }
        // The first line answers the watch; each one after it is a change.
        const QJsonObject first = QJsonDocument::fromJson(readLine(fd, &buffer)).object();
        if (!first.value("ok").toBool()) {
            ::close(fd);
            if (guard) {
                QMetaObject::invokeMethod(guard, [guard] { guard->m_watching = false; }, Qt::QueuedConnection);
            }
            return;
        }
        for (;;) {
            const QByteArray line = readLine(fd, &buffer);
            if (line.isEmpty() || !guard) {
                break;
            }
            QMetaObject::invokeMethod(guard, [guard] {
                ++guard->m_revision;
                emit guard->changed();
            }, Qt::QueuedConnection);
        }
        ::close(fd);
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

QVariantList Store::icsFiles() const
{
    QList<QFileInfo> found;
    QDirIterator it(downloads(), {"*.ics", "*.ICS", "*.ical", "*.ifb"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        found << QFileInfo(it.next());
    }
    std::sort(found.begin(), found.end(), [](const QFileInfo &a, const QFileInfo &b) { return a.lastModified() > b.lastModified(); });
    QVariantList out;
    for (const QFileInfo &f : std::as_const(found)) {
        out << QVariantMap{{"path", f.absoluteFilePath()}, {"name", f.fileName()},
                           {"when", f.lastModified().toMSecsSinceEpoch()}};
    }
    return out;
}

QString Store::readFile(const QString &path) const
{
    QFile f(path.startsWith(QLatin1String("file:")) ? QUrl(path).toLocalFile() : path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 16 * 1024 * 1024) {
        return {};
    }
    return QString::fromUtf8(f.readAll());
}

QString Store::saveToDownloads(const QString &name, const QString &text) const
{
    QString base = name;
    base.replace(QRegularExpression(QStringLiteral("[/\\\\:*?\"<>|]")), QStringLiteral(" "));
    base = base.trimmed().isEmpty() ? tr("Event") : base.trimmed();
    QDir().mkpath(downloads());
    QString path = downloads() + "/" + base + ".ics";
    for (int i = 2; QFile::exists(path); ++i) {
        path = QStringLiteral("%1/%2 (%3).ics").arg(downloads(), base).arg(i);
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return {};
    }
    f.write(text.toUtf8());
    return path;
}
