#include "protection.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QRegularExpression>

namespace {
const QString HELPER = "/usr/libexec/wild-settings/wild-settings-helper";
const QString MAC_OFF = "/etc/NetworkManager/conf.d/60-wildos-private-address-off.conf";
const QString RESTART_HOURS = "/etc/systemd/system/wild-locked-restart.service.d/60-wildos-hours.conf";
const QString STORE = "org.freedesktop.impl.portal.PermissionStore";
const QString STORE_PATH = "/org/freedesktop/impl/portal/PermissionStore";

using PermissionMap = QMap<QString, QStringList>;

// The portal's tables: camera and microphone live in "devices", location in
// its own table, where the first entry is the accuracy ("NONE" blocks).
QString tableFor(const QString &resource)
{
    return resource == "location" ? "location" : "devices";
}
} // namespace

Protection::Protection(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<PermissionMap>();
    QDBusConnection::sessionBus().connect(STORE, STORE_PATH, STORE, "Changed", this, SLOT(storeChanged()));
    refresh();
}

bool Protection::helperAvailable() const
{
    return QFile::exists(HELPER) && QFile::exists("/usr/bin/pkexec");
}

QString Protection::unitState(const QString &unit)
{
    QProcess p;
    p.start("systemctl", {"is-enabled", unit});
    p.waitForFinished(2000);
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}

void Protection::refresh()
{
    m_usbDevice = !QDir(QStringLiteral("/sys/class/udc")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System).isEmpty();
    QFile usbMode(QStringLiteral("/run/wildos/usb-mode"));
    m_usbMode = usbMode.open(QIODevice::ReadOnly) ? QString::fromUtf8(usbMode.readAll()).trimmed() : QStringLiteral("none");
    m_netloc = QFile::exists(QStringLiteral("/etc/geoclue/conf.d/91-wildos-network-location.conf"));
    // data_role reads "[host] device": the bracketed one is in use.
    m_usbRole.clear();
    QFile role(QStringLiteral("/sys/class/typec/port0/data_role"));
    if (role.open(QIODevice::ReadOnly)) {
        const QString r = QString::fromUtf8(role.readAll());
        m_usbRole = r.contains(QLatin1String("[host]")) ? QStringLiteral("host") : QStringLiteral("device");
    }
    const QString usb = unitState("wildos-usb-lock.service");
    m_usbAvail = !usb.isEmpty() && usb != "not-found";
    m_usbLock = usb == "enabled";
    const QString restart = unitState("wild-locked-restart.service");
    m_restartAvail = !restart.isEmpty() && restart != "not-found";
    m_restart = restart == "enabled";
    m_restartHours = 18;
    QFile hours(RESTART_HOURS);
    if (hours.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const auto m = QRegularExpression("WILD_RESTART_AFTER_HOURS=(\\d+)").match(QString::fromUtf8(hours.readAll()));
        if (m.hasMatch()) {
            m_restartHours = m.captured(1).toInt();
        }
    }
    const QString fw = unitState("wildos-firewall.service");
    m_firewallAvail = !fw.isEmpty() && fw != "not-found";
    m_firewall = fw == "enabled";
    m_privateMac = QFile::exists("/usr/lib/NetworkManager/conf.d/50-wildos-privacy.conf") && !QFile::exists(MAC_OFF);
    m_localDiscovery = QFile::exists("/etc/wildos/firewall.d/input/lan-discovery.nft");
    const QString ssh = unitState("ssh.service");
    m_sshAvail = !ssh.isEmpty() && ssh != "not-found";
    m_ssh = ssh == "enabled";
    m_sudoAvail = QFile::exists("/usr/bin/sudo");
    m_admin = QFile::exists("/etc/wildos/admin-access");
    m_chargeFile.clear();
    m_chargeLimit = 100;
    m_adaptive = QFile::exists("/etc/wildos/adaptive-charging");
    QDir supplies("/sys/class/power_supply");
    for (const QString &name : supplies.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System)) {
        QFile f(supplies.filePath(name + "/charge_control_end_threshold"));
        if (f.open(QIODevice::ReadOnly)) {
            m_chargeFile = f.fileName();
            m_chargeLimit = QString::fromUtf8(f.readAll()).trimmed().toInt();
            break;
        }
    }
    m_privateDns = QStringLiteral("auto");
    m_privateDnsHost.clear();
    QFile dns("/etc/systemd/resolved.conf.d/60-wildos-private-dns.conf");
    if (dns.open(QIODevice::ReadOnly | QIODevice::Text)) {
        for (const QString &line : QString::fromUtf8(dns.readAll()).split('\n')) {
            if (line.startsWith("# mode: ")) {
                const QStringList mode = line.mid(8).trimmed().split(' ');
                m_privateDns = mode.value(0);
                m_privateDnsHost = mode.value(1);
            }
        }
    }
    emit changed();
}

void Protection::set(const QString &what, bool on)
{
    static const QStringList known = {"usb-lock", "restart-locked", "private-mac", "firewall", "discovery", "ssh", "sudo", "netloc"};
    if (!known.contains(what) || !m_busy.isEmpty()) {
        return;
    }
    // Administrator access only comes on with the PIN (setAdminAccess).
    if (what == u"sudo" && on) {
        return;
    }
    runHelper(what, {what, on ? "on" : "off"});
}

void Protection::setAdminAccess(bool on, const QString &pin)
{
    if (!m_busy.isEmpty()) {
        return;
    }
    if (!on) {
        runHelper("sudo", {"sudo", "off"});
        return;
    }
    QByteArray input = pin.toUtf8() + '\n';
    runHelper("sudo", {"sudo", "on"}, input);
    input.fill('\0');
}

void Protection::setRestartHours(int hours)
{
    static const QList<int> known = {8, 12, 18, 24, 36};
    if (!known.contains(hours) || !m_busy.isEmpty()) {
        return;
    }
    runHelper("restart-locked", {"restart-locked", "on", QString::number(hours)});
}

void Protection::setChargeLimit(int percent)
{
    if ((percent != 80 && percent != 100 && percent != 0) || m_chargeFile.isEmpty() || !m_busy.isEmpty()) {
        return;
    }
    runHelper("charge-limit", {"charge-limit", percent == 0 ? QStringLiteral("adaptive") : QString::number(percent)});
}

void Protection::setUsbMode(const QString &mode)
{
    static const QStringList known = {"none", "mtp", "ptp", "tether", "midi"};
    if (!known.contains(mode) || !m_usbDevice || !m_busy.isEmpty()) {
        return;
    }
    runHelper("usb", {"usb", mode});
}

void Protection::setUsbRole(const QString &role)
{
    if ((role != u"host" && role != u"device") || m_usbRole.isEmpty() || !m_busy.isEmpty()) {
        return;
    }
    runHelper("usb-role", {"usb-role", role});
}

void Protection::setPrivateDns(const QString &mode, const QString &host)
{
    static const QStringList known = {"off", "auto", "cloudflare", "quad9", "host"};
    if (!known.contains(mode) || !m_busy.isEmpty() || (mode == "host" && host.trimmed().isEmpty())) {
        return;
    }
    QStringList args = {"dns", mode};
    if (mode == "host") {
        args << host.trimmed();
    }
    runHelper("dns", args);
}

void Protection::runHelper(const QString &what, const QStringList &args, const QByteArray &input)
{
    if (!helperAvailable()) {
        m_error = tr("This change needs the Wild OS settings helper, which is not installed.");
        emit changed();
        return;
    }
    m_busy = what;
    m_error.clear();
    emit changed();
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus status) {
        if (status != QProcess::NormalExit || code != 0) {
            const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
            // pkexec: 126 means the user dismissed or was refused, 127 not authorised.
            m_error = code == 126 || code == 127 ? tr("Wild OS could not get permission to change this.")
                                                 : (err.isEmpty() ? tr("That did not work. Nothing was changed.") : err);
        }
        m_busy.clear();
        proc->deleteLater();
        refresh();
    });
    proc->start("pkexec", QStringList{HELPER} + args);
    if (!input.isEmpty()) {
        proc->write(input);
    }
    proc->closeWriteChannel();
}

void Protection::clearError()
{
    m_error.clear();
    emit changed();
}

void Protection::storeChanged()
{
    ++m_revision;
    emit permissionsChanged();
}

QVariantList Protection::appPermissions(const QString &resource) const
{
    QVariantList out;
    QDBusInterface store(STORE, STORE_PATH, STORE, QDBusConnection::sessionBus());
    QDBusMessage reply = store.call("Lookup", tableFor(resource), resource);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        return out;
    }
    PermissionMap perms;
    reply.arguments().at(0).value<QDBusArgument>() >> perms;
    for (auto it = perms.cbegin(); it != perms.cend(); ++it) {
        const QString first = it.value().value(0);
        QString value = "ask";
        // wild-apps writes a plain no for a refused location, which is not an
        // accuracy, so the refusals are checked first.
        if (first == "no" || first == "NONE") {
            value = "block";
        } else if (first == "yes" || (resource == "location" && !first.isEmpty())) {
            value = "allow";
        }
        out.append(QVariantMap{{"appId", it.key()}, {"value", value}});
    }
    return out;
}

QString Protection::appPermission(const QString &resource, const QString &appId) const
{
    for (const QVariant &v : appPermissions(resource)) {
        if (v.toMap().value("appId") == appId) {
            return v.toMap().value("value").toString();
        }
    }
    return "ask";
}

void Protection::setAppPermission(const QString &resource, const QString &appId, const QString &value)
{
    QDBusInterface store(STORE, STORE_PATH, STORE, QDBusConnection::sessionBus());
    const QString table = tableFor(resource);
    if (value == "ask") {
        store.call("DeletePermission", table, resource, appId);
    } else {
        QStringList perm;
        if (resource == "location") {
            // The portal reads the accuracy and the time; Store apps' sandbox
            // (wild-apps) looks for yes or no in the same entry.
            perm = {value == "allow" ? "EXACT" : "NONE", QString::number(QDateTime::currentSecsSinceEpoch()),
                    value == "allow" ? "yes" : "no"};
        } else {
            perm = {value == "allow" ? "yes" : "no"};
        }
        store.call("SetPermission", table, true, resource, appId, perm);
    }
    storeChanged();
}
