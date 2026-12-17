#include "sandbox.h"

#include "common.h"
#include "installer.h"
#include "lifecycle.h"
#include "locationwatch.h"
#include "speech.h"
#include "vpnservice.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDir>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>
#include <QProcess>
#include <QRandomGenerator>
#include <QSet>
#include <QSettings>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include <fcntl.h>
#include <pty.h>
#include <pwd.h>
#include <sys/wait.h>
#include <termios.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#include <string>
#include <vector>

// The GPU's own sysfs entries: Mesa reads them to learn which driver a
// /dev/dri node belongs to, and without them it drew every app in software
// (llvmpipe) on the processor. Only the GPU and display devices are shown,
// not the rest of /sys, which names the phone's hardware.
static QStringList gpuSysfs()
{
    QStringList a;
    QSet<QString> bound;
    const auto nodes = QDir(QStringLiteral("/dev/dri")).entryInfoList(QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo &node : nodes) {
        struct stat st;
        if (::stat(QFile::encodeName(node.filePath()).constData(), &st) != 0 || !S_ISCHR(st.st_mode)) {
            continue;
        }
        const QString link = QStringLiteral("/sys/dev/char/%1:%2").arg(major(st.st_rdev)).arg(minor(st.st_rdev));
        const QString nodeDir = QFileInfo(link).canonicalFilePath();
        const QString device = QFileInfo(link + QStringLiteral("/device")).canonicalFilePath();
        if (nodeDir.isEmpty() || device.isEmpty() || !nodeDir.startsWith(device + QLatin1Char('/'))) {
            continue;
        }
        if (!bound.contains(device)) {
            bound.insert(device);
            a << QStringLiteral("--ro-bind") << device << device;
        }
        a << QStringLiteral("--symlink") << nodeDir << link;
    }
    return a;
}

namespace {

const char *STORE = "org.freedesktop.impl.portal.PermissionStore";
const char *STORE_PATH = "/org/freedesktop/impl/portal/PermissionStore";

// Where each prompted permission lives in the portal permission store, the
// same entries Settings > App info and the shell's portal backend use.
QPair<QString, QString> storeEntry(const QString &resource)
{
    if (resource == u"location") {
        return {QStringLiteral("location"), QStringLiteral("location")};
    }
    if (resource == u"vpn") {
        return {QStringLiteral("wildos-vpn"), QStringLiteral("vpn")};
    }
    return {QStringLiteral("devices"), resource};
}

// Sends one JSON line, with any file descriptors attached (up to 32: a
// picked set of files, the camera, a recording pipe).
void sendLine(int socket, const QJsonObject &reply, const QList<int> &fds)
{
    const QByteArray line = QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n';
    iovec iov{const_cast<char *>(line.constData()), size_t(line.size())};
    msghdr msg{};
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    const int n = int(qMin<qsizetype>(fds.size(), 32));
    alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int) * 32)] = {};
    if (n > 0) {
        msg.msg_control = control;
        msg.msg_controllen = CMSG_SPACE(sizeof(int) * n);
        cmsghdr *c = CMSG_FIRSTHDR(&msg);
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_RIGHTS;
        c->cmsg_len = CMSG_LEN(sizeof(int) * n);
        memcpy(CMSG_DATA(c), fds.constData(), sizeof(int) * n);
    }
    ::sendmsg(socket, &msg, MSG_NOSIGNAL);
}

void sendLine(int socket, const QJsonObject &reply, int fd = -1)
{
    sendLine(socket, reply, fd >= 0 ? QList<int>{fd} : QList<int>{});
}

// Children of `wild-apps run` (the D-Bus filter, bubblewrap, a recorder)
// end with it even when it is killed outright, so none is left behind.
void dieWithParent(QProcess &p)
{
    p.setChildProcessModifier([] { ::prctl(PR_SET_PDEATHSIG, SIGTERM); });
}

// The app's way to the camera, microphone and location. It runs outside
// the sandbox; the sandbox never sees those devices, so this is the only
// way to them. It answers from the permission store, asks the person
// through the shell's prompt when there is no answer yet, and hands over
// only what was allowed.
class Broker : public QObject
{
public:
    Broker(const QString &appId, const QStringList &declared, QObject *parent)
        : QObject(parent), m_appId(appId), m_declared(declared)
    {
    }

    bool listen(const QString &path)
    {
        QLocalServer::removeServer(path);
        m_server.setSocketOptions(QLocalServer::UserAccessOption);
        connect(&m_server, &QLocalServer::newConnection, this, [this] {
            while (QLocalSocket *s = m_server.nextPendingConnection()) {
                connect(s, &QLocalSocket::readyRead, this, [this, s] {
                    while (s->canReadLine()) {
                        handle(s, QJsonDocument::fromJson(s->readLine()).object());
                    }
                });
                connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
            }
        });
        return m_server.listen(path);
    }

    // The app has ended: what it was recording stops. "While using" grants
    // stay, as Android keeps them: they cover each time the app is open,
    // and the app cannot run in the background to use them otherwise.
    // Deleting them here asked again at every start. "Once" grants never
    // reached the store.
    void endSession()
    {
        for (QProcess *p : std::as_const(m_recorders)) {
            p->kill();
            p->waitForFinished(1000);
        }
        // Host shells end with the app, as a closed terminal hangs up.
        for (pid_t pid : std::as_const(m_shells)) {
            ::kill(-pid, SIGHUP);
            ::kill(pid, SIGHUP);
            ::waitpid(pid, nullptr, WNOHANG);
        }
    }

private:
    void handle(QLocalSocket *s, const QJsonObject &req)
    {
        const QString op = req.value("op").toString();
        const QString reason = req.value("reason").toString().left(200);
        const int fd = int(s->socketDescriptor());
        QPointer<QLocalSocket> guard(s);
        auto reply = [guard, fd](const QJsonObject &o, int passFd = -1) {
            if (guard) {
                sendLine(fd, o, passFd);
            }
        };
        if (op == u"request") {
            const QString resource = req.value("resource").toString();
            decide(resource, reason, [this, reply, resource](const QString &answer) {
                // An "Allow once" asked for ahead of use covers that next use.
                if (answer == u"once") {
                    m_once.insert(resource);
                }
                reply({{"answer", answer}});
            });
        } else if (op == u"microphone") {
            decide("microphone", reason, [this, reply](const QString &answer) {
                if (answer == u"deny") {
                    reply({{"ok", false}, {"error", "denied"}});
                    return;
                }
                openMicrophone(reply);
            });
        } else if (op == u"camera") {
            decide("camera", reason, [reply](const QString &answer) {
                if (answer == u"deny") {
                    reply({{"ok", false}, {"error", "denied"}});
                    return;
                }
                if (!switchOn("camera")) {
                    reply({{"ok", false}, {"error", "switched-off"}});
                    return;
                }
                const int dev = ::open("/dev/video0", O_RDWR | O_CLOEXEC);
                if (dev < 0) {
                    reply({{"ok", false}, {"error", "absent"}});
                    return;
                }
                reply({{"ok", true}}, dev);
                ::close(dev);
            });
        } else if (op == u"host-shell") {
            // Developer options > Administrator access: the Wild OS
            // Terminal runs its shell on the phone itself, outside the
            // sandbox (which never lets sudo raise privileges), and gets
            // the terminal's master side. Only that app, only as installed
            // from an official repository, only while the switch is on.
            if (!hostShellAllowed()) {
                reply({{"ok", false}, {"error", "denied"}});
            } else if (req.value("probe").toBool()) {
                reply({{"ok", true}});
            } else {
                int master = -1;
                const pid_t pid = spawnHostShell(req.value("rows").toInt(24), req.value("cols").toInt(80),
                                                 req.value("root").toBool(), &master);
                if (pid < 0) {
                    reply({{"ok", false}, {"error", "failed"}});
                } else {
                    m_shells.insert(pid);
                    reply({{"ok", true}}, master);
                    ::close(master);
                }
            }
        } else if (op == u"location") {
            decide("location", reason, [this, reply](const QString &answer) {
                if (answer == u"deny") {
                    reply({{"ok", false}, {"error", "denied"}});
                    return;
                }
                if (!switchOn("location")) {
                    reply({{"ok", false}, {"error", "switched-off"}});
                    return;
                }
                locate(reply);
            });
        } else if (op == u"background") {
            // The window hands back to its receiver (it released the app id
            // first), as it leaves the screen for good or before it closes.
            if (!m_declared.contains("background") || !Lifecycle::backgroundAllowed(m_appId)) {
                reply({{"ok", false}, {"error", "denied"}});
            } else {
                Lifecycle::startReceiver(m_appId);
                reply({{"ok", Lifecycle::receiverRunning(m_appId)}});
            }
        } else if (op == u"location-watch") {
            // Level 2: updates until the app closes this connection. One
            // GeoClue client for the whole watch, and one answer from the
            // person (or the permission store) for all of it.
            const QString accuracy = req.value("accuracy").toString("exact");
            const int interval = qBound(0, req.value("interval").toInt(1000), 3600 * 1000);
            decide("location", reason, [this, guard, reply, accuracy, interval](const QString &answer) {
                if (answer == u"deny") {
                    reply({{"ok", false}, {"error", "denied"}});
                    return;
                }
                if (!switchOn("location")) {
                    reply({{"ok", false}, {"error", "switched-off"}});
                    return;
                }
                if (!guard) {
                    return;
                }
                auto *watch = new LocationWatch(m_appId, guard);
                if (!watch->start(accuracy, interval)) {
                    delete watch;
                    reply({{"ok", false}, {"error", "absent"}});
                    return;
                }
                reply({{"ok", true}, {"event", "watching"}});
                auto send = [this, guard, reply, watch](QJsonObject fix) {
                    // The quick controls' switch can go off mid-watch.
                    if (!switchOn("location")) {
                        reply({{"ok", false}, {"error", "switched-off"}});
                        watch->stop();
                        if (guard) {
                            guard->disconnectFromServer();
                        }
                        return;
                    }
                    fix.insert("ok", true);
                    fix.insert("event", "location");
                    reply(fix);
                };
                connect(watch, &LocationWatch::updated, this, send);
                if (const QJsonObject now = watch->current(); !now.isEmpty()) {
                    send(now);
                }
            });
        } else if (op == u"speak" || op == u"speak-stop") {
            // Level 2: the platform voice. Speaking is sound, so it needs
            // the audio permission; nothing is asked.
            if (!m_declared.contains("audio")) {
                reply({{"ok", false}, {"error", "denied"}});
                return;
            }
            if (!m_speech) {
                m_speech = std::make_unique<Speech>(m_appId);
            }
            if (op == u"speak-stop") {
                m_speech->stop();
                reply({{"ok", true}});
                return;
            }
            const QString error = m_speech->say(req.value("text").toString(), req.value("locale").toString(),
                                                req.value("rate").toInt(0), req.value("important").toBool());
            reply(error.isEmpty() ? QJsonObject{{"ok", true}} : QJsonObject{{"ok", false}, {"error", error}});
        } else if (op == u"pick") {
            pick(req, s);
        } else if (op == u"vpn") {
            // Level 2 (proposed): Android's VpnService. The person is asked
            // once ("prepare"), and a "Keep blocked" answer is never asked
            // again; listing never asks.
            const QString action = req.value("action").toString();
            auto run = [this, req, s, reply] {
                if (!m_vpn) {
                    m_vpn = new VpnService(m_appId, this);
                }
                m_vpn->handle(req, s, [reply](const QJsonObject &o) { reply(o); });
            };
            if (!m_declared.contains("vpn")) {
                reply({{"ok", false}, {"error", "denied"}});
            } else if (action == u"list" || action == u"watch") {
                if (stored("vpn") != u"yes") {
                    reply({{"ok", false}, {"error", "not-prepared"}});
                    return;
                }
                run();
            } else {
                decide("vpn", reason.isEmpty() ? QStringLiteral("It asked to set up a VPN.") : reason,
                       [this, reply, run](const QString &answer) {
                    if (answer == u"deny") {
                        reply({{"ok", false}, {"error", "denied"}});
                        return;
                    }
                    run();
                });
            }
        } else {
            reply({{"ok", false}, {"error", "unknown-request"}});
        }
    }

    // The permission store's answer for this app, without asking.
    QString stored(const QString &resource) const
    {
        const auto e = storeEntry(resource);
        QDBusMessage lookup = QDBusMessage::createMethodCall(STORE, STORE_PATH, STORE, "Lookup");
        lookup << e.first << e.second;
        const QDBusMessage found = QDBusConnection::sessionBus().call(lookup, QDBus::Block, 3000);
        if (found.type() != QDBusMessage::ReplyMessage || found.arguments().isEmpty()) {
            return {};
        }
        const QDBusArgument arg = found.arguments().first().value<QDBusArgument>();
        QMap<QString, QStringList> perms;
        arg >> perms;
        return perms.value(m_appId).value(0);
    }

    // The quick controls' Camera, Microphone and Location switches
    // (shell.conf privacy/*) are the phone-wide gate under every per-app grant.
    static bool switchOn(const QString &resource)
    {
        QSettings shell("wildos", "shell");
        return shell.value("privacy/" + resource, false).toBool();
    }

    void decide(const QString &resource, const QString &reason, const std::function<void(QString)> &done)
    {
        if (!kPromptedPermissions.contains(resource) || !m_declared.contains(resource)) {
            done(QStringLiteral("deny")); // not in the manifest: never asked
            return;
        }
        if (m_once.remove(resource)) {
            done(QStringLiteral("once"));
            return;
        }
        const auto e = storeEntry(resource);
        QDBusMessage lookup = QDBusMessage::createMethodCall(STORE, STORE_PATH, STORE, "Lookup");
        lookup << e.first << e.second;
        const QDBusMessage found = QDBusConnection::sessionBus().call(lookup, QDBus::Block, 3000);
        if (found.type() == QDBusMessage::ReplyMessage && !found.arguments().isEmpty()) {
            const QDBusArgument arg = found.arguments().first().value<QDBusArgument>();
            QMap<QString, QStringList> perms;
            arg >> perms;
            const QStringList mine = perms.value(m_appId);
            if (mine.contains("yes")) {
                done(QStringLiteral("while-using"));
                return;
            }
            if (mine.contains("no")) {
                done(QStringLiteral("deny"));
                return;
            }
        }
        QDBusMessage ask = QDBusMessage::createMethodCall("org.wildos.Shell.Portal", "/org/wildos/Shell/Permissions",
                                                          "org.wildos.Shell.Permissions", "Ask");
        ask << m_appId << resource << reason;
        // The person may take their time over the prompt.
        auto *watch = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(ask, 10 * 60 * 1000), this);
        connect(watch, &QDBusPendingCallWatcher::finished, this, [this, watch, resource, e, done] {
            watch->deleteLater();
            QDBusPendingReply<QString> r = *watch;
            const QString answer = r.isError() ? QStringLiteral("deny") : r.value();
            QDBusInterface store(STORE, STORE_PATH, STORE, QDBusConnection::sessionBus());
            if (answer == u"while-using") {
                store.call("SetPermission", e.first, true, e.second, m_appId, QStringList{"yes"});
            } else if (answer == u"deny" && !r.isError()) {
                store.call("SetPermission", e.first, true, e.second, m_appId, QStringList{"no"});
            }
            if (r.isError()) {
                qWarning("wild-apps: no permission prompt available: %s", qPrintable(r.error().message()));
            }
            done(answer == u"once" || answer == u"while-using" ? answer : QStringLiteral("deny"));
        });
    }

    // Files at first use: the person picks in the platform's picker, which
    // runs outside the sandbox and sees their folders; the app gets open
    // file descriptors for exactly what was picked ("/proc/self/fd/N"
    // inside), never the folders themselves. A folder picked with "keep"
    // is also bound into the sandbox from the next start on.
    void pick(const QJsonObject &req, QLocalSocket *s)
    {
        const QString mode = req.value("mode").toString("open");
        if (!QStringList{"open", "open-multiple", "folder", "save"}.contains(mode)) {
            sendLine(int(s->socketDescriptor()), {{"ok", false}, {"error", "unknown-mode"}});
            return;
        }
        if (m_picking) {
            sendLine(int(s->socketDescriptor()), {{"ok", false}, {"error", "busy"}});
            return;
        }
        m_picking = true;
        QStringList args = {"--mode", mode, "--app", appName()};
        if (!req.value("title").toString().isEmpty()) {
            args << "--title" << req.value("title").toString().left(80);
        }
        if (!req.value("name").toString().isEmpty()) {
            args << "--name" << QFileInfo(req.value("name").toString()).fileName().left(120);
        }
        QStringList filters;
        for (const QJsonValue &f : req.value("suffixes").toArray()) {
            const QString suffix = f.toString().remove('/').remove('*').remove('.').left(10);
            if (!suffix.isEmpty()) {
                filters << suffix;
            }
        }
        if (!filters.isEmpty()) {
            args << "--suffixes" << filters.join(',');
        }
        const bool offerKeep = mode == u"folder" && req.value("keep").toBool();
        if (offerKeep) {
            args << "--offer-keep";
        }
        auto *picker = new QProcess(this);
        dieWithParent(*picker);
        QPointer<QLocalSocket> guard(s);
        connect(picker, &QProcess::finished, this, [this, picker, guard, mode, offerKeep](int code) {
            picker->deleteLater();
            m_picking = false;
            if (!guard) {
                return;
            }
            const int sock = int(guard->socketDescriptor());
            QStringList picked =
                QString::fromUtf8(picker->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
            // The person, not the app, decides whether access is kept.
            const bool keep = offerKeep && picked.removeAll("#keep") > 0;
            if (code != 0 || picked.isEmpty()) {
                sendLine(sock, {{"ok", false}, {"error", "cancelled"}});
                return;
            }
            const QString home = QDir::homePath() + "/";
            QList<int> fds;
            QJsonArray names;
            for (const QString &p : picked) {
                const QString path = mode == u"save" ? QFileInfo(p).absoluteFilePath() : QFileInfo(p).canonicalFilePath();
                // The picker only offers the person's own folders; check
                // again here rather than trust a path on a pipe.
                if (!path.startsWith(home) || path.mid(home.size()).contains("/.") || path.mid(home.size()).startsWith('.')) {
                    continue;
                }
                const int flags = mode == u"save"     ? O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC
                                  : mode == u"folder" ? O_RDONLY | O_DIRECTORY | O_CLOEXEC
                                                      : O_RDONLY | O_CLOEXEC;
                const int fd = ::open(path.toUtf8().constData(), flags, 0644);
                if (fd >= 0) {
                    fds << fd;
                    names.append(QFileInfo(path).fileName());
                }
                if (keep) {
                    Lifecycle::addGrant(m_appId, path);
                }
            }
            if (fds.isEmpty()) {
                sendLine(sock, {{"ok", false}, {"error", "failed"}});
                return;
            }
            sendLine(sock, {{"ok", true}, {"names", names}, {"count", int(fds.size())}, {"kept", keep}}, fds);
            for (int fd : std::as_const(fds)) {
                ::close(fd);
            }
        });
        // In its own app scope: wildos-perfd freezes whatever is not on
        // screen, and the picker on screen must not be counted as part of
        // the app (whose scope it would otherwise share) behind it.
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");
        env.insert("QT_QUICK_CONTROLS_STYLE", "Basic");
        picker->setProcessEnvironment(env);
        const QString unit = QString("app-wild-org.wildos.FilePicker-%1%2")
                                 .arg(QCoreApplication::applicationPid())
                                 .arg(QRandomGenerator::global()->bounded(1000));
        picker->start("systemd-run", QStringList{"--user", "--scope", "--quiet", "--collect", "--slice=app.slice",
                                                "--unit=" + unit, "--", "/usr/libexec/wild-apps/wild-file-picker"}
                                         + args);
        if (!picker->waitForStarted(5000)) {
            m_picking = false;
            picker->deleteLater();
            sendLine(int(s->socketDescriptor()), {{"ok", false}, {"error", "absent"}});
        }
    }

    QString appName() const
    {
        const QString name = Installer::manifest(m_appId).value("name").toString();
        return name.isEmpty() ? m_appId : name;
    }

    // Raw 16-bit mono 48 kHz from the default microphone through a pipe.
    void openMicrophone(const std::function<void(QJsonObject, int)> &reply)
    {
        if (!switchOn("microphone")) {
            reply({{"ok", false}, {"error", "switched-off"}}, -1);
            return;
        }
        int pipeFds[2];
        if (::pipe2(pipeFds, O_CLOEXEC) != 0) {
            reply({{"ok", false}, {"error", "failed"}}, -1);
            return;
        }
        auto *rec = new QProcess(this);
        dieWithParent(*rec);
        rec->setStandardOutputFile(QString("/proc/self/fd/%1").arg(pipeFds[1]));
        rec->start("parec", {"--raw", "--format=s16le", "--rate=48000", "--channels=1",
                             "--client-name=" + m_appId});
        ::close(pipeFds[1]);
        if (!rec->waitForStarted(3000)) {
            ::close(pipeFds[0]);
            reply({{"ok", false}, {"error", "absent"}}, -1);
            rec->deleteLater();
            return;
        }
        m_recorders.append(rec);
        // With no microphone the recorder stops at once; say so.
        if (rec->waitForFinished(700)) {
            ::close(pipeFds[0]);
            reply({{"ok", false}, {"error", "absent"}}, -1);
            return;
        }
        reply({{"ok", true}, {"format", "s16le"}, {"rate", 48000}, {"channels", 1}}, pipeFds[0]);
        ::close(pipeFds[0]);
    }

    // One position from GeoClue, asked for as this app.
    void locate(const std::function<void(QJsonObject, int)> &reply)
    {
        auto bus = QDBusConnection::systemBus();
        QDBusInterface manager("org.freedesktop.GeoClue2", "/org/freedesktop/GeoClue2/Manager",
                               "org.freedesktop.GeoClue2.Manager", bus);
        const QDBusReply<QDBusObjectPath> client = manager.call("GetClient");
        if (!client.isValid()) {
            reply({{"ok", false}, {"error", "absent"}}, -1);
            return;
        }
        const QString path = client.value().path();
        QDBusInterface props("org.freedesktop.GeoClue2", path, "org.freedesktop.DBus.Properties", bus);
        props.call("Set", "org.freedesktop.GeoClue2.Client", "DesktopId", QVariant::fromValue(QDBusVariant(m_appId)));
        props.call("Set", "org.freedesktop.GeoClue2.Client", "RequestedAccuracyLevel",
                   QVariant::fromValue(QDBusVariant(uint(8))));
        auto *state = new QObject(this);
        auto finish = [this, state, path, reply](const QJsonObject &o) {
            if (!state->property("done").toBool()) {
                state->setProperty("done", true);
                QDBusInterface c("org.freedesktop.GeoClue2", path, "org.freedesktop.GeoClue2.Client",
                                 QDBusConnection::systemBus());
                c.call("Stop");
                reply(o, -1);
                state->deleteLater();
            }
        };
        auto *poll = new QTimer(state);
        QElapsedTimer *clock = new QElapsedTimer;
        clock->start();
        connect(poll, &QTimer::timeout, state, [finish, path, clock] {
            QDBusInterface c("org.freedesktop.GeoClue2", path, "org.freedesktop.GeoClue2.Client",
                             QDBusConnection::systemBus());
            const QString loc = c.property("Location").value<QDBusObjectPath>().path();
            if (!loc.isEmpty() && loc != u"/") {
                QDBusInterface l("org.freedesktop.GeoClue2", loc, "org.freedesktop.GeoClue2.Location",
                                 QDBusConnection::systemBus());
                finish({{"ok", true}, {"latitude", l.property("Latitude").toDouble()},
                        {"longitude", l.property("Longitude").toDouble()},
                        {"accuracy", l.property("Accuracy").toDouble()}});
                delete clock;
            } else if (clock->elapsed() > 20000) {
                finish({{"ok", false}, {"error", "absent"}});
                delete clock;
            }
        });
        QDBusInterface c("org.freedesktop.GeoClue2", path, "org.freedesktop.GeoClue2.Client", bus);
        const QDBusMessage started = c.call("Start");
        if (started.type() == QDBusMessage::ErrorMessage) {
            finish({{"ok", false}, {"error", "absent"}});
            delete clock;
            return;
        }
        poll->start(500);
    }

    bool hostShellAllowed() const
    {
        if (m_appId != u"org.wildos.Terminal" || !QFileInfo::exists("/etc/wildos/admin-access")) {
            return false;
        }
        const QString from = installedFrom(m_appId);
        for (const Repo &r : loadRepos()) {
            if (r.name == from) {
                return r.official;
            }
        }
        return false;
    }

    // The person's login shell on a new pseudo terminal, in their home,
    // with a plain environment (none of the sandbox's).
    // With root, sudo -i in place of the shell: Terminal's Root shell, which
    // asks for the PIN (or fingerprint) itself.
    pid_t spawnHostShell(int rows, int cols, bool root, int *master)
    {
        reapShells();
        const passwd *pw = ::getpwuid(::getuid());
        const std::string shell = pw && pw->pw_shell && *pw->pw_shell ? pw->pw_shell : "/bin/bash";
        const std::string home = pw && pw->pw_dir ? pw->pw_dir : QDir::homePath().toStdString();
        const std::string user = pw && pw->pw_name ? pw->pw_name : "";
        const std::string base = shell.substr(shell.rfind('/') + 1);
        const std::string argv0 = "-" + base;
        std::vector<std::string> envStore = {
            "HOME=" + home, "USER=" + user, "LOGNAME=" + user, "SHELL=" + shell,
            "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin",
            "TERM=xterm-256color", "COLORTERM=truecolor"};
        for (const char *k : {"LANG", "LC_ALL", "XDG_RUNTIME_DIR", "DBUS_SESSION_BUS_ADDRESS", "WAYLAND_DISPLAY"}) {
            if (const char *v = ::getenv(k)) {
                envStore.push_back(std::string(k) + "=" + v);
            }
        }
        std::vector<char *> envp;
        for (auto &e : envStore) {
            envp.push_back(e.data());
        }
        envp.push_back(nullptr);
        std::string a0 = argv0;
        std::string sudo = "/usr/bin/sudo", sudoName = "sudo", login = "-i";
        char *shellArgv[] = {a0.data(), nullptr};
        char *rootArgv[] = {sudoName.data(), login.data(), nullptr};
        char **argv = root ? rootArgv : shellArgv;
        const std::string program = root ? sudo : shell;

        winsize ws{};
        ws.ws_row = static_cast<unsigned short>(qBound(2, rows, 500));
        ws.ws_col = static_cast<unsigned short>(qBound(2, cols, 1000));
        termios tio{};
        cfmakeraw(&tio);
        tio.c_iflag = ICRNL | IXON | IUTF8;
        tio.c_oflag = OPOST | ONLCR;
        tio.c_cflag = CS8 | CREAD;
        tio.c_lflag = ISIG | ICANON | ECHO | ECHOE | ECHOK | IEXTEN | ECHOCTL | ECHOKE;
        tio.c_cc[VINTR] = 0x03;
        tio.c_cc[VQUIT] = 0x1c;
        tio.c_cc[VERASE] = 0x7f;
        tio.c_cc[VKILL] = 0x15;
        tio.c_cc[VEOF] = 0x04;
        tio.c_cc[VSTART] = 0x11;
        tio.c_cc[VSTOP] = 0x13;
        tio.c_cc[VSUSP] = 0x1a;
        tio.c_cc[VWERASE] = 0x17;
        tio.c_cc[VLNEXT] = 0x16;
        tio.c_cc[VMIN] = 1;
        cfsetispeed(&tio, B38400);
        cfsetospeed(&tio, B38400);

        int fd = -1;
        const pid_t pid = ::forkpty(&fd, nullptr, &tio, &ws);
        if (pid < 0) {
            return -1;
        }
        if (pid == 0) {
            sigset_t none;
            sigemptyset(&none);
            sigprocmask(SIG_SETMASK, &none, nullptr);
            for (int sig : {SIGINT, SIGQUIT, SIGTERM, SIGHUP, SIGPIPE, SIGCHLD}) {
                ::signal(sig, SIG_DFL);
            }
            if (::chdir(home.c_str()) != 0) {
                if (::chdir("/") != 0) {
                }
            }
            ::execve(program.c_str(), argv, envp.data());
            ::_exit(127);
        }
        *master = fd;
        if (!m_shellReaper.isActive()) {
            QObject::connect(&m_shellReaper, &QTimer::timeout, this, [this] { reapShells(); }, Qt::UniqueConnection);
            m_shellReaper.start(2000);
        }
        return pid;
    }

    void reapShells()
    {
        for (auto it = m_shells.begin(); it != m_shells.end();) {
            if (::waitpid(*it, nullptr, WNOHANG) != 0) {
                it = m_shells.erase(it);
            } else {
                ++it;
            }
        }
        if (m_shells.isEmpty()) {
            m_shellReaper.stop();
        }
    }

    QSet<pid_t> m_shells;
    QTimer m_shellReaper;
    QString m_appId;
    QStringList m_declared;
    VpnService *m_vpn = nullptr;
    QLocalServer m_server;
    QSet<QString> m_once;
    QList<QProcess *> m_recorders;
    bool m_picking = false;
    std::unique_ptr<Speech> m_speech;
};

// The user's folder for a files:* permission.
QString userFolder(const QString &permission)
{
    static const QHash<QString, QStandardPaths::StandardLocation> map = {
        {"files:documents", QStandardPaths::DocumentsLocation},
        {"files:downloads", QStandardPaths::DownloadLocation},
        {"files:music", QStandardPaths::MusicLocation},
        {"files:pictures", QStandardPaths::PicturesLocation},
        {"files:videos", QStandardPaths::MoviesLocation}};
    return QStandardPaths::writableLocation(map.value(permission));
}

// NetworkManager's Metered for the connection in use: yes or a guess of yes.
bool meteredNow()
{
    QDBusInterface nm("org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager",
                      "org.freedesktop.NetworkManager", QDBusConnection::systemBus());
    const uint metered = nm.property("Metered").toUInt();
    return metered == 1 || metered == 3;
}

// Settings > Apps > Special app access > Network access turns an app's
// network off (~/.config/wildos/app-network.conf, [ID] allowed=false), and
// Settings > Network > Data Saver keeps it from apps working in the
// background on a metered connection, unless the app is marked
// unrestricted there. Either takes effect at the app's next start.
bool networkAllowed(const QString &id, bool background)
{
    QSettings apps("wildos", "app-network");
    if (!apps.value(id + "/allowed", true).toBool()) {
        return false;
    }
    if (background && QSettings("wildos", "shell").value("network/dataSaver", false).toBool()
        && !apps.value(id + "/unrestricted", false).toBool()) {
        return !meteredNow();
    }
    return true;
}

bool waitForSocket(const QString &path, int ms)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (QFileInfo::exists(path)) {
            return true;
        }
        QThread::msleep(20);
    }
    return false;
}

} // namespace

int Sandbox::run(const QString &id, const QStringList &command, bool background, const QStringList &extraArgs)
{
    const QJsonObject m = Installer::manifest(id);
    if (m.isEmpty()) {
        fail(QStringLiteral("%1 is not installed").arg(id));
    }
    if (const QString e = checkManifest(m); !e.isEmpty()) {
        fail(e);
    }
    QStringList perms;
    for (const QJsonValue &v : m.value("permissions").toArray()) {
        perms << v.toString();
    }
    if (background && !Lifecycle::backgroundAllowed(id)) {
        fail(QStringLiteral("%1 may not run in the background").arg(id));
    }
    // Settings > Battery > Battery Saver > Extreme saver: no app works in
    // the background at all; calls and texts are the system's own.
    if (background && QSettings("wildos", "shell").value("power/extremeSaver", false).toBool()) {
        fail(QStringLiteral("%1 is paused by Extreme saver").arg(id));
    }
    // Settings > Apps > Unused apps > Pause activity if unused: an app not
    // opened for 90 days does no work in the background until it is.
    if (background && QSettings("wildos", "shell").value("apps/pauseUnused", true).toBool()) {
        QSettings last(QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation)
                           + "/wildos/usage/last-used.ini", QSettings::IniFormat);
        const QDateTime used = QDateTime::fromString(last.value("apps/" + id).toString(), Qt::ISODate);
        const QDateTime since = used.isValid() ? used : QFileInfo(Paths::currentDir(id)).lastModified();
        if (since.isValid() && since.daysTo(QDateTime::currentDateTime()) > 90) {
            fail(QStringLiteral("%1 has not been opened for 90 days, so it stays paused in the background").arg(id));
        }
    }
    if (perms.contains("network") && !networkAllowed(id, background)) {
        perms.removeAll("network");
    }

    const QString home = QDir::homePath();
    const QString uid = QString::number(::getuid());
    const QString hostRun = qEnvironmentVariable("XDG_RUNTIME_DIR", "/run/user/" + uid);
    const QString run = "/run/user/" + uid;
    Lifecycle::sweep();
    QDir().mkpath(Paths::runtimeDir(id));
    QFile::setPermissions(Paths::runtimeDir(id), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QString rt = Paths::instanceDir(id, QCoreApplication::applicationPid());
    QDir(rt).removeRecursively();
    QDir().mkpath(rt);
    QFile::setPermissions(rt, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QString data = Paths::dataDir(id);
    QDir().mkpath(data);
    const QString appRoot = QFileInfo(Paths::currentDir(id)).canonicalFilePath();

    // Session bus through a filter: portals, the accessibility bus, and
    // notifications only when the app has that permission. Nothing else,
    // including the shell's own interfaces and other apps.
    QProcess proxy;
    QStringList proxyArgs = {qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS"), rt + "/bus", "--filter",
                             "--talk=org.freedesktop.portal.*", "--talk=org.a11y.Bus"};
    if (perms.contains("notifications")) {
        proxyArgs << "--talk=org.freedesktop.Notifications";
    }
    proxyArgs << "--own=" + id;
    // An app that plays sound may publish its media session (MPRIS) under
    // its own id only, so the lock screen and pull-down can show and
    // control it and the shell keeps it running while it plays (D57). The
    // wildcard also admits the ".instanceN" names some players add; the
    // id in the name is still the app's own, which the shell reads.
    if (perms.contains("audio")) {
        proxyArgs << "--own=org.mpris.MediaPlayer2." + id + ".*";
    }
    proxy.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    dieWithParent(proxy);
    proxy.start("xdg-dbus-proxy", proxyArgs);
    if (!proxy.waitForStarted(3000) || !waitForSocket(rt + "/bus", 3000)) {
        fail(QStringLiteral("cannot start the D-Bus filter (xdg-dbus-proxy)"));
    }

    Broker broker(id, perms, QCoreApplication::instance());
    if (!broker.listen(rt + "/broker")) {
        fail(QStringLiteral("cannot start the permission broker"));
    }

    QStringList a = {"--unshare-all", "--die-with-parent", "--new-session", "--clearenv"};
    if (perms.contains("network")) {
        a << "--share-net";
    }
    a << "--ro-bind" << "/usr" << "/usr"
      << "--symlink" << "usr/bin" << "/bin" << "--symlink" << "usr/sbin" << "/sbin"
      << "--symlink" << "usr/lib" << "/lib";
    if (QFileInfo::exists("/usr/lib64")) {
        a << "--symlink" << "usr/lib64" << "/lib64";
    }
    // Only the parts of /etc that programs need to run, show text and find
    // the time; nothing that names the device or its networks.
    for (const char *e : {"/etc/fonts", "/etc/ld.so.cache", "/etc/ld.so.conf", "/etc/ld.so.conf.d", "/etc/localtime",
                          "/etc/passwd", "/etc/group", "/etc/nsswitch.conf", "/etc/alternatives",
                          "/etc/ssl", "/etc/ca-certificates", "/etc/xdg", "/etc/drirc", "/etc/vulkan"}) {
        a << "--ro-bind-try" << e << e;
    }
    if (perms.contains("network")) {
        for (const char *e : {"/etc/resolv.conf", "/etc/hosts", "/etc/host.conf", "/etc/gai.conf",
                              "/run/systemd/resolve"}) {
            a << "--ro-bind-try" << e << e;
        }
    }
    a << "--ro-bind-try" << "/var/cache/fontconfig" << "/var/cache/fontconfig"
      << "--proc" << "/proc" << "--dev" << "/dev" << "--dev-bind-try" << "/dev/dri" << "/dev/dri"
      << "--tmpfs" << "/tmp" << "--tmpfs" << "/run"
      << "--dir" << run << "--chmod" << "0700" << run;
    a << gpuSysfs();
    const QString wayland = qEnvironmentVariable("WAYLAND_DISPLAY", "wayland-0");
    // -try: a receiver started before the display is up runs without one.
    a << "--ro-bind-try" << hostRun + "/" + wayland << run + "/wayland-0"
      << "--bind" << rt + "/bus" << run + "/bus"
      << "--bind" << rt + "/broker" << run + "/wild-broker";
    if (perms.contains("audio") && QFileInfo::exists(hostRun + "/pulse/native")) {
        a << "--ro-bind" << hostRun + "/pulse/native" << run + "/pulse/native";
    }
    a << "--ro-bind" << appRoot << "/app";
    // The app's home is its own data directory, at the real home's path so
    // nothing has to know the difference. The real home is not there.
    a << "--bind" << data << home;
    // The look (dark or light, accent, text size) without the rest of
    // ~/.config/wildos: the shell keeps a copy of style.conf alone here.
    a << "--ro-bind-try" << hostRun + "/wildos-style" << home + "/.config/wildos";
    for (const QString &p : std::as_const(perms)) {
        if (!p.startsWith("files:")) {
            continue;
        }
        const QString folder = userFolder(p);
        if (!folder.isEmpty()) {
            QDir().mkpath(folder);
            a << "--bind" << folder << folder;
        }
    }
    // Folders the person picked with "keep access" (the file picker), at
    // their usual paths.
    for (const QString &folder : Lifecycle::grants(id)) {
        a << "--bind-try" << folder << folder;
    }
    a << "--chdir" << home;

    auto env = [&a](const QString &k, const QString &v) { a << "--setenv" << k << v; };
    env("HOME", home);
    env("USER", qEnvironmentVariable("USER"));
    env("PATH", "/usr/bin:/bin");
    env("XDG_RUNTIME_DIR", run);
    env("WAYLAND_DISPLAY", "wayland-0");
    env("DBUS_SESSION_BUS_ADDRESS", "unix:path=" + run + "/bus");
    env("WILD_BROKER", run + "/wild-broker");
    env("WILD_APP_ID", id);
    env("WILD_PLATFORM_LEVEL", QString::number(kPlatformLevel));
    if (background) {
        env("WILD_BACKGROUND", "1");
    }
    env("XDG_CURRENT_DESKTOP", "Wild");
    env("XDG_SESSION_TYPE", "wayland");
    env("QT_QPA_PLATFORM", "wayland");
    env("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");
    env("QT_QUICK_CONTROLS_STYLE", "Basic");
    env("LD_LIBRARY_PATH", "/app/files/lib");
    // Settings > Security and privacy > Hardened memory: GrapheneOS's
    // hardened_malloc in every app, its light variant (D46: the full one
    // costs Qt apps too much memory). Off in Settings for an app that
    // misbehaves with it.
    static const QString hardened = QStringLiteral("/usr/lib/hardened_malloc/libhardened_malloc-light.so");
    if (QFile::exists(hardened) && QSettings("wildos", "shell").value("security/hardenedMemory", true).toBool()) {
        env("LD_PRELOAD", hardened);
    }
    env("QML_IMPORT_PATH", "/app/files/qml");
    if (perms.contains("audio")) {
        env("PULSE_SERVER", "unix:" + run + "/pulse/native");
    }
    for (const char *k : {"LANG", "LANGUAGE", "LC_ALL", "LC_TIME", "LC_NUMERIC", "LC_MONETARY", "LC_MESSAGES",
                          "TZ", "QT_SCALE_FACTOR", "QT_LOGGING_RULES",
                          // The session's input method (wild-keyboard's Qt plugin, D56): without
                          // it a sandboxed app falls back to Qt's default and the keyboard
                          // ignores field hints and never hides.
                          "QT_IM_MODULE", "QT_IM_MODULES"}) {
        if (qEnvironmentVariableIsSet(k)) {
            env(k, qEnvironmentVariable(k));
        }
    }
    if (command.isEmpty()) {
        a << "/app/files/" + m.value("exec").toString();
        if (background) {
            a << manifestArgs(m, "background");
        }
        a << extraArgs;
    } else {
        a << command;
    }

    QProcess app;
    app.setProcessChannelMode(QProcess::ForwardedChannels);
    app.setInputChannelMode(QProcess::ForwardedInputChannel);
    dieWithParent(app);
    // Stopped on purpose (below) counts as a clean exit, so systemd does not
    // take a stopped receiver for a failed one.
    static bool stopping = false;
    QObject::connect(&app, &QProcess::finished, QCoreApplication::instance(), [&app] {
        QCoreApplication::exit(stopping ? 0 : app.exitCode());
    });

    // Killed politely (the shell closing the app, systemd stopping a
    // receiver): stop the sandbox and fall through to the clean-up below,
    // instead of leaving the D-Bus filter and runtime directory behind.
    static int stopPipe[2] = {-1, -1};
    if (::pipe2(stopPipe, O_CLOEXEC) == 0) {
        for (int sig : {SIGTERM, SIGINT, SIGHUP}) {
            ::signal(sig, [](int) {
                const char c = 1;
                [[maybe_unused]] auto n = ::write(stopPipe[1], &c, 1);
            });
        }
        auto *stop = new QSocketNotifier(stopPipe[0], QSocketNotifier::Read, QCoreApplication::instance());
        QObject::connect(stop, &QSocketNotifier::activated, QCoreApplication::instance(), [&app] {
            stopping = true;
            app.terminate();
            if (!app.waitForFinished(3000)) {
                app.kill();
            }
        });
    }

    app.start("bwrap", a);
    if (!app.waitForStarted(5000)) {
        proxy.kill();
        fail(QStringLiteral("cannot start the sandbox (bubblewrap)"));
    }
    const int rc = QCoreApplication::exec();
    broker.endSession();
    proxy.terminate();
    proxy.waitForFinished(2000);
    QDir(rt).removeRecursively();
    // The window closed: the receiver takes over again (it handed over to
    // the window when it opened).
    if (!background && command.isEmpty()) {
        Lifecycle::startReceiver(id);
    }
    return rc;
}
