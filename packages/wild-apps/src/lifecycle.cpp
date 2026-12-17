#include "lifecycle.h"

#include "common.h"
#include "installer.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>

#include <csignal>
#include <unistd.h>

namespace {

const char *STORE = "org.freedesktop.impl.portal.PermissionStore";
const char *STORE_PATH = "/org/freedesktop/impl/portal/PermissionStore";
// The person's answer to "may this app run in the background", in the
// permission store beside the other per-app answers, so Settings reads and
// changes it the same way.
const char *BG_TABLE = "wildos-background";
const char *BG_ID = "background";

QString storedBackground(const QString &id)
{
    QDBusMessage lookup = QDBusMessage::createMethodCall(STORE, STORE_PATH, STORE, "Lookup");
    lookup << QString(BG_TABLE) << QString(BG_ID);
    const QDBusMessage found = QDBusConnection::sessionBus().call(lookup, QDBus::Block, 3000);
    if (found.type() != QDBusMessage::ReplyMessage || found.arguments().isEmpty()) {
        return {};
    }
    const QDBusArgument arg = found.arguments().first().value<QDBusArgument>();
    QMap<QString, QStringList> perms;
    arg >> perms;
    return perms.value(id).value(0);
}

bool declares(const QJsonObject &m, const QString &permission)
{
    for (const QJsonValue &v : m.value("permissions").toArray()) {
        if (v.toString() == permission) {
            return true;
        }
    }
    return false;
}

// The session environment a unit started by the user manager needs, which
// systemd-run passes on with -E. The manager's own copy may predate the
// session.
QStringList sessionEnv()
{
    QStringList out;
    for (const char *k : {"WAYLAND_DISPLAY", "DBUS_SESSION_BUS_ADDRESS", "XDG_RUNTIME_DIR", "LANG", "LANGUAGE",
                          "LC_ALL", "TZ", "QT_IM_MODULE", "QT_IM_MODULES", "XDG_CURRENT_DESKTOP"}) {
        if (qEnvironmentVariableIsSet(k)) {
            out << "-E" << QString("%1=%2").arg(k, qEnvironmentVariable(k));
        }
    }
    return out;
}

QString receiverUnit(const QString &id)
{
    return "wild-bg-" + Lifecycle::unitName(id) + ".service";
}

QString unitProperty(const QString &unit, const QString &property)
{
    QProcess p;
    p.start("systemctl", {"--user", "show", "-p", property, "--value", unit});
    p.waitForFinished(5000);
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}

bool alive(qint64 pid)
{
    return pid > 0 && QFileInfo::exists(QString("/proc/%1").arg(pid));
}

QString readProc(qint64 pid, const char *file)
{
    QFile f(QString("/proc/%1/%2").arg(pid).arg(file));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

} // namespace

QString Lifecycle::unitName(const QString &id)
{
    // As wild-shell's AppScope::escape, so both name an app the same way.
    QString out;
    const QByteArray utf8 = id.toUtf8();
    for (int i = 0; i < utf8.size(); ++i) {
        const char c = utf8.at(i);
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ':'
                           || c == '_' || (c == '.' && i > 0);
        out += plain ? QString(QLatin1Char(c)) : QStringLiteral("\\x%1").arg(uint(uchar(c)), 2, 16, QLatin1Char('0'));
    }
    return out;
}

bool Lifecycle::launch(const QString &id, const QStringList &args)
{
    const QString unit = QString("app-wild-%1-%2").arg(unitName(id)).arg(QRandomGenerator::global()->bounded(1u << 30));
    QStringList cmd = {"--user", "--scope", "--quiet", "--collect", "--slice=app.slice", "--unit=" + unit,
                       "--description=" + id, "--", "wild-apps", "run", id};
    for (const QString &a : args) {
        cmd << "--arg" << a;
    }
    return QProcess::startDetached("systemd-run", cmd);
}

bool Lifecycle::backgroundAllowed(const QString &id)
{
    const QJsonObject m = Installer::manifest(id);
    return !m.isEmpty() && declares(m, "background") && storedBackground(id) != u"no";
}

void Lifecycle::setBackground(const QString &id, bool on)
{
    auto bus = QDBusConnection::sessionBus();
    if (on) {
        QDBusMessage del = QDBusMessage::createMethodCall(STORE, STORE_PATH, STORE, "DeletePermission");
        del << QString(BG_TABLE) << QString(BG_ID) << id;
        bus.call(del, QDBus::Block, 3000);
        startReceiver(id);
    } else {
        QDBusMessage set = QDBusMessage::createMethodCall(STORE, STORE_PATH, STORE, "SetPermission");
        set << QString(BG_TABLE) << true << QString(BG_ID) << id << QStringList{"no"};
        bus.call(set, QDBus::Block, 3000);
        stopReceiver(id);
    }
}

bool Lifecycle::receiverRunning(const QString &id)
{
    const QString state = unitProperty(receiverUnit(id), "ActiveState");
    return state == u"active" || state == u"activating" || state == u"reloading";
}

void Lifecycle::startReceiver(const QString &id)
{
    if (!backgroundAllowed(id) || receiverRunning(id)) {
        return;
    }
    // The receiver's own service, not an app-wild-*.scope: wildos-perfd
    // manages only those, so it never freezes this one. Its caps take the
    // place of the freezer: a small CPU share it cannot exceed, a memory
    // ceiling, and restarts that slow down from 10 s to 15 min when it
    // keeps failing, so a broken receiver cannot spin.
    QStringList cmd = {"--user", "--quiet", "--collect", "--slice=app.slice",
                       "--unit=" + receiverUnit(id),
                       "--description=" + id + " in the background",
                       "-p", "Restart=on-failure", "-p", "RestartSec=10s", "-p", "RestartSteps=6",
                       "-p", "RestartMaxDelaySec=15min", "-p", "StartLimitIntervalSec=0",
                       "-p", "CPUQuota=5%", "-p", "CPUWeight=20", "-p", "MemoryHigh=128M",
                       "-p", "MemoryMax=256M", "-p", "Nice=10", "-p", "IOWeight=20"};
    cmd << sessionEnv() << "--" << "wild-apps" << "run" << "--background" << id;
    QProcess::execute("systemd-run", cmd);
}

void Lifecycle::stopReceiver(const QString &id)
{
    QProcess::execute("systemctl", {"--user", "stop", receiverUnit(id)});
}

void Lifecycle::startAllReceivers()
{
    for (const QJsonValue &v : Installer::installed()) {
        startReceiver(v.toObject().value("id").toString());
    }
}

QJsonArray Lifecycle::backgroundList()
{
    QJsonArray out;
    for (const QJsonValue &v : Installer::installed()) {
        const QJsonObject m = v.toObject();
        if (!declares(m, "background")) {
            continue;
        }
        const QString id = m.value("id").toString();
        const QString unit = receiverUnit(id);
        const bool running = receiverRunning(id);
        const qlonglong cpu = running ? unitProperty(unit, "CPUUsageNSec").toLongLong() : 0;
        const qlonglong mem = running ? unitProperty(unit, "MemoryCurrent").toLongLong() : 0;
        out.append(QJsonObject{{"id", id},
                               {"name", m.value("name")},
                               {"reason", m.value("uses").toObject().value("background")},
                               {"allowed", storedBackground(id) != u"no"},
                               {"running", running},
                               {"cpuSeconds", double(cpu) / 1e9},
                               {"memory", double(mem > 0 && mem < (1LL << 50) ? mem : 0)},
                               {"restarts", unitProperty(unit, "NRestarts").toInt()}});
    }
    return out;
}

QJsonArray Lifecycle::shareTargets(const QStringList &mimeTypes)
{
    QJsonArray out;
    for (const QJsonValue &v : Installer::installed()) {
        const QJsonObject m = v.toObject();
        const QJsonArray accepts = m.value("share").toObject().value("mime").toArray();
        bool match = accepts.isEmpty() ? false : mimeTypes.isEmpty();
        for (const QJsonValue &a : accepts) {
            const QRegularExpression re(QRegularExpression::wildcardToRegularExpression(a.toString()));
            for (const QString &t : mimeTypes) {
                match = match || re.match(t).hasMatch();
            }
        }
        if (match) {
            out.append(QJsonObject{{"id", m.value("id")}, {"name", m.value("name")},
                                   {"icon", m.value("iconPath")}, {"mime", accepts}});
        }
    }
    return out;
}

QString Lifecycle::share(const QString &id, const QStringList &files, const QString &text)
{
    const QJsonObject m = Installer::manifest(id);
    if (m.isEmpty() || !m.contains("share")) {
        fail(QStringLiteral("%1 does not take shares").arg(id));
    }
    // Shares older than a week are gone; the app has had them.
    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-7);
    for (const QFileInfo &old : QDir(Paths::sharedDir(id)).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (old.lastModified() < cutoff) {
            QDir(old.absoluteFilePath()).removeRecursively();
        }
    }
    const QString dir = Paths::sharedDir(id) + "/" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz");
    QDir().mkpath(dir);
    for (const QString &f : files) {
        const QFileInfo fi(f);
        if (!fi.isFile() || !QFile::copy(fi.absoluteFilePath(), dir + "/" + fi.fileName())) {
            QDir(dir).removeRecursively();
            fail(QStringLiteral("cannot share %1").arg(f));
        }
    }
    if (!text.isEmpty()) {
        QFile t(dir + "/shared.txt");
        if (t.open(QIODevice::WriteOnly)) {
            t.write(text.toUtf8());
        }
    }
    // Inside the sandbox the app's data directory is bound over the home,
    // so the app finds the folder under ~/Shared.
    const QString inside = QDir::homePath() + "/Shared/" + QFileInfo(dir).fileName();
    if (!launch(id, manifestArgs(m, "share") << inside)) {
        fail(QStringLiteral("cannot open %1").arg(id));
    }
    return dir;
}

QStringList Lifecycle::grants(const QString &id)
{
    QStringList out;
    for (const QJsonValue &v : readJsonFile(Paths::grantsFile(id)).value("folders").toArray()) {
        const QString path = QFileInfo(v.toString()).canonicalFilePath();
        // Only the person's own folders, never their home itself or a
        // hidden directory holding other programs' state.
        if (!path.isEmpty() && path.startsWith(QDir::homePath() + "/") && !path.contains("/.")) {
            out << path;
        }
    }
    return out;
}

void Lifecycle::addGrant(const QString &id, const QString &path)
{
    QStringList list = grants(id);
    if (!list.contains(path)) {
        list << path;
    }
    writeJsonFile(Paths::grantsFile(id), {{"folders", QJsonArray::fromStringList(list)}});
}

void Lifecycle::removeGrant(const QString &id, const QString &path)
{
    QStringList list = grants(id);
    list.removeAll(QFileInfo(path).canonicalFilePath());
    writeJsonFile(Paths::grantsFile(id), {{"folders", QJsonArray::fromStringList(list)}});
}

void Lifecycle::sweep()
{
    // Instance directories are named after the `wild-apps run` that made
    // them; once that process is gone, so is the directory.
    QString run = qEnvironmentVariable("XDG_RUNTIME_DIR", QDir::tempPath());
    for (const QFileInfo &app : QDir(run + "/wild-apps").entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        for (const QFileInfo &inst : QDir(app.absoluteFilePath()).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot)) {
            bool numeric = false;
            const qint64 pid = inst.fileName().toLongLong(&numeric);
            if (numeric ? !alive(pid) || !readProc(pid, "comm").startsWith("wild-apps") : true) {
                if (inst.isDir()) {
                    QDir(inst.absoluteFilePath()).removeRecursively();
                } else {
                    QFile::remove(inst.absoluteFilePath());
                }
            }
        }
    }
    // A D-Bus filter whose `wild-apps run` was killed outright (before
    // filters died with their parent) keeps running with nobody to serve.
    const uint uid = ::getuid();
    for (const QFileInfo &p : QDir("/proc").entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool numeric = false;
        const qint64 pid = p.fileName().toLongLong(&numeric);
        if (!numeric || p.ownerId() != uid) {
            continue;
        }
        const QString cmdline = readProc(pid, "cmdline");
        if (!cmdline.startsWith("xdg-dbus-proxy") && !cmdline.contains("/xdg-dbus-proxy")) {
            continue;
        }
        if (!cmdline.contains("/wild-apps/")) {
            continue;
        }
        static const QRegularExpression ppidRe("PPid:\\s*(\\d+)");
        const qint64 ppid = ppidRe.match(readProc(pid, "status")).captured(1).toLongLong();
        if (!readProc(ppid, "comm").startsWith("wild-apps")) {
            ::kill(pid_t(pid), SIGTERM);
        }
    }
}
