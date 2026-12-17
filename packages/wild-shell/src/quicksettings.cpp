#include "quicksettings.h"
#include "dbusasync.h"
#include "gsetting.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusObjectPath>
#include <QDBusServiceWatcher>
#include <QSettings>
#include <QTimer>

using namespace DBusAsync;

static const QString RFKILL = "org.gnome.SettingsDaemon.Rfkill";
static const QString RFKILL_PATH = "/org/gnome/SettingsDaemon/Rfkill";
static const QString NM = "org.freedesktop.NetworkManager";
static const QString NM_PATH = "/org/freedesktop/NetworkManager";
static const QString MM = "org.freedesktop.ModemManager1";
static const QString MM_PATH = "/org/freedesktop/ModemManager1";
// power-profiles-daemon's current name, then its older one.
static const QStringList PROFILES = {"org.freedesktop.UPower.PowerProfiles", "net.hadess.PowerProfiles"};

// The EditControls board's sections, its defaults, and the tiles on offer.
// Cast and Scan code are on the board but have nothing behind them on the
// phone, so they are not offered; a layout that still names them loses
// them on load (cleaned()).
static const QStringList kFirstPull = {"wifi", "bluetooth", "quiet", "torch", "camera", "mic", "location", "hotspot"};
static const QStringList kExpanded = {"data", "rotate", "airplane", "record"};
static const QStringList kAll = {"wifi", "bluetooth", "quiet", "torch", "camera", "mic", "location", "hotspot",
                                 "data", "rotate", "airplane", "saver", "night", "record"};

QuickSettings::QuickSettings(QObject *parent)
    : QObject(parent)
{
    auto session = QDBusConnection::sessionBus();
    auto system = QDBusConnection::systemBus();

    session.connect(RFKILL, RFKILL_PATH, PROPS, "PropertiesChanged", this,
                    SLOT(rfkillChanged(QString, QVariantMap, QStringList)));
    readRfkill();

    system.connect(NM, NM_PATH, PROPS, "PropertiesChanged", this,
                   SLOT(nmChanged(QString, QVariantMap, QStringList)));
    readNm();
    // ModemManager usually finds the modem after the shell has started, and
    // finds it again after a modem firmware crash.
    const QString objects = QStringLiteral("org.freedesktop.DBus.ObjectManager");
    system.connect(MM, MM_PATH, objects, "InterfacesAdded", this, SLOT(modemsChanged()));
    system.connect(MM, MM_PATH, objects, "InterfacesRemoved", this, SLOT(modemsChanged()));
    // Signal, state and radio changes on any modem (an empty path is any).
    system.connect(MM, QString(), "org.freedesktop.DBus.Properties", "PropertiesChanged", this,
                   SLOT(modemsChanged()));
    auto *mm = new QDBusServiceWatcher(MM, system,
                                       QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration,
                                       this);
    connect(mm, &QDBusServiceWatcher::serviceRegistered, this, &QuickSettings::modemsChanged);
    connect(mm, &QDBusServiceWatcher::serviceUnregistered, this, &QuickSettings::modemsChanged);
    readModems();

    // Whichever name the installed power-profiles-daemon uses. It may start
    // after the shell, or be restarted; the tile follows it either way.
    for (const QString &name : PROFILES) {
        const QString path = "/" + QString(name).replace('.', '/');
        system.connect(name, path, PROPS, "PropertiesChanged", this,
                       SLOT(profilesChanged(QString, QVariantMap, QStringList)));
    }
    auto *ppd = new QDBusServiceWatcher(this);
    ppd->setConnection(system);
    ppd->setWatchedServices(PROFILES);
    ppd->setWatchMode(QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration);
    connect(ppd, &QDBusServiceWatcher::serviceRegistered, this, &QuickSettings::readProfiles);
    connect(ppd, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &name) {
        if (name == m_profilesService) {
            m_hasProfiles = false;
            m_profilesService.clear();
            m_profile.clear();
            emit changed();
            readProfiles();
        }
    });
    readProfiles();

    m_night = new GSetting("org.gnome.settings-daemon.plugins.color", "night-light-enabled", this);
    connect(m_night, &GSetting::changed, this, &QuickSettings::changed);

    loadLayout();
}

void QuickSettings::readRfkill()
{
    getAll(QDBusConnection::sessionBus(), RFKILL, RFKILL_PATH, RFKILL, this, [this](const QVariantMap &p) {
        m_hasAirplane = p.value("HasAirplaneMode", false).toBool();
        m_airplane = p.value("AirplaneMode", false).toBool();
        emit changed();
    }, false);
}

void QuickSettings::rfkillChanged(const QString &, const QVariantMap &, const QStringList &)
{
    readRfkill();
}

void QuickSettings::readNm()
{
    getAll(QDBusConnection::systemBus(), NM, NM_PATH, NM, this, [this](const QVariantMap &p) {
        m_mobileData = p.value("WwanEnabled", false).toBool();
        emit changed();
    }, false);
}

void QuickSettings::nmChanged(const QString &, const QVariantMap &props, const QStringList &)
{
    if (props.contains("WwanEnabled")) {
        m_mobileData = props.value("WwanEnabled").toBool();
        emit changed();
    }
}

void QuickSettings::readModems()
{
    // Data is only offered with a modem to carry it.
    call(QDBusConnection::systemBus(), MM, MM_PATH, "org.freedesktop.DBus.ObjectManager",
         "GetManagedObjects", {}, this, [this](const QDBusMessage &reply) {
             bool any = false;
             int level = 0;
             QString network;
             bool noService = true;
             if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
                 const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
                 QMap<QDBusObjectPath, QMap<QString, QVariantMap>> objects;
                 arg >> objects;
                 any = !objects.isEmpty();
                 if (any) {
                     const QVariantMap modem = objects.first().value("org.freedesktop.ModemManager1.Modem");
                     // MM_MODEM_STATE_REGISTERED and up have a network;
                     // below it (no SIM, failed, searching) there is none.
                     noService = modem.value("State").toInt() < 8;
                     if (!noService) {
                         uint percent = 0;
                         bool recent = false;
                         const QDBusArgument quality = modem.value("SignalQuality").value<QDBusArgument>();
                         quality.beginStructure();
                         quality >> percent >> recent;
                         quality.endStructure();
                         level = percent >= 70 ? 4 : percent >= 50 ? 3 : percent >= 30 ? 2 : percent >= 10 ? 1 : 0;
                         const uint tech = modem.value("AccessTechnologies").toUInt();
                         network = (tech & (1u << 15)) ? "5G"
                                 : (tech & ((1u << 14) | (1u << 16) | (1u << 17))) ? "LTE"
                                 : (tech & (0xfu << 6)) ? "H+"
                                 : (tech & (1u << 5)) ? "3G"
                                 : (tech & (1u << 4)) ? "E"
                                 : (tech & ((1u << 1) | (1u << 2) | (1u << 3))) ? "G" : "";
                     }
                 }
             }
             if (any != m_hasModem || level != m_signalLevel || network != m_network || noService != m_noService) {
                 m_hasModem = any;
                 m_signalLevel = level;
                 m_network = network;
                 m_noService = noService;
                 emit changed();
             }
         }, false);
}

void QuickSettings::modemsChanged()
{
    readModems();
}

void QuickSettings::readProfiles()
{
    for (const QString &name : PROFILES) {
        const QString path = "/" + QString(name).replace('.', '/');
        getAll(QDBusConnection::systemBus(), name, path, name, this, [this, name](const QVariantMap &p) {
            // The current name wins over the old one when both answer, in
            // whichever order the replies come.
            if (p.isEmpty() || (m_hasProfiles && m_profilesService != name && m_profilesService == PROFILES.first())) {
                return;
            }
            m_hasProfiles = true;
            m_profilesService = name;
            m_profile = p.value("ActiveProfile").toString();
            emit changed();
        }, false);
    }
}

void QuickSettings::profilesChanged(const QString &iface, const QVariantMap &props, const QStringList &)
{
    if (iface == m_profilesService && props.contains("ActiveProfile")) {
        m_profile = props.value("ActiveProfile").toString();
        emit changed();
    }
}

bool QuickSettings::nightLight() const
{
    return m_night && m_night->valid() && m_night->value().toBool();
}

bool QuickSettings::hasNightLight() const
{
    return m_night && m_night->valid();
}

void QuickSettings::setAirplane(bool on)
{
    if (!m_hasAirplane) {
        return;
    }
    m_airplane = on;
    emit changed();
    set(QDBusConnection::sessionBus(), RFKILL, RFKILL_PATH, RFKILL, "AirplaneMode", on);
}

void QuickSettings::setMobileData(bool on)
{
    if (!m_hasModem) {
        return;
    }
    m_mobileData = on;
    emit changed();
    set(QDBusConnection::systemBus(), NM, NM_PATH, NM, "WwanEnabled", on);
}

void QuickSettings::setPowerSaver(bool on)
{
    if (!m_hasProfiles) {
        return;
    }
    m_profile = on ? "power-saver" : "balanced";
    emit changed();
    const QString path = "/" + QString(m_profilesService).replace('.', '/');
    set(QDBusConnection::systemBus(), m_profilesService, path, m_profilesService, "ActiveProfile", m_profile);
    // A refused switch (polkit, a daemon going away) would leave the tile
    // showing what was asked; the daemon's own answer puts it right.
    QTimer::singleShot(1500, this, &QuickSettings::readProfiles);
}

void QuickSettings::setNightLight(bool on)
{
    if (hasNightLight()) {
        m_night->set(on);
    }
}

static QStringList cleaned(const QStringList &ids, QStringList &seen)
{
    QStringList out;
    for (const QString &id : ids) {
        if (kAll.contains(id) && !seen.contains(id)) {
            out.append(id);
            seen.append(id);
        }
    }
    return out;
}

void QuickSettings::loadLayout()
{
    QSettings s("wildos", "shell");
    QStringList seen;
    const QStringList firstPull = s.contains("controls/firstPull")
        ? cleaned(s.value("controls/firstPull").toStringList(), seen) : cleaned(kFirstPull, seen);
    const QStringList expanded = s.contains("controls/expanded")
        ? cleaned(s.value("controls/expanded").toStringList(), seen) : cleaned(kExpanded, seen);
    // shell.conf changes for many other reasons; Edit controls is left alone
    // unless the layout itself changed.
    if (firstPull == m_firstPull && expanded == m_expanded) {
        return;
    }
    m_firstPull = firstPull;
    m_expanded = expanded;
    emit layoutChanged();
}

QStringList QuickSettings::available() const
{
    QStringList out;
    for (const QString &id : kAll) {
        if (!m_firstPull.contains(id) && !m_expanded.contains(id)) {
            out.append(id);
        }
    }
    return out;
}

QStringList QuickSettings::allTiles() const
{
    return kAll;
}

void QuickSettings::setLayout(const QStringList &firstPull, const QStringList &expandedOnly)
{
    QStringList seen;
    m_firstPull = cleaned(firstPull, seen);
    m_expanded = cleaned(expandedOnly, seen);
    QSettings s("wildos", "shell");
    // QSettings writes a one-item list as a plain string; an empty list
    // still has to be told apart from "never set".
    s.setValue("controls/firstPull", m_firstPull.isEmpty() ? QVariant(QStringList{""}) : QVariant(m_firstPull));
    s.setValue("controls/expanded", m_expanded.isEmpty() ? QVariant(QStringList{""}) : QVariant(m_expanded));
    emit layoutChanged();
}

void QuickSettings::resetLayout()
{
    QSettings s("wildos", "shell");
    s.remove("controls/firstPull");
    s.remove("controls/expanded");
    loadLayout();
}
