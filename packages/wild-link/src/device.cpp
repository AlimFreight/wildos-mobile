#include "modules.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusVariant>
#include <QJsonArray>
#include <QProcess>

namespace {
const QString UPOWER = QStringLiteral("org.freedesktop.UPower");
const QString UPOWER_DEVICE = QStringLiteral("/org/freedesktop/UPower/devices/DisplayDevice");
const QString PROPS = QStringLiteral("org.freedesktop.DBus.Properties");
const QString MPRIS_PREFIX = QStringLiteral("org.mpris.MediaPlayer2.");
const QString MPRIS_PATH = QStringLiteral("/org/mpris/MediaPlayer2");
const QString MPRIS_PLAYER = QStringLiteral("org.mpris.MediaPlayer2.Player");

QVariant dbusProperty(const QDBusConnection &bus, const QString &service, const QString &path, const QString &iface,
                  const QString &name)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(service, path, PROPS, "Get");
    msg << iface << name;
    const QDBusReply<QDBusVariant> reply = bus.call(msg, QDBus::Block, 1500);
    return reply.isValid() ? reply.value().variant() : QVariant();
}
} // namespace

Battery::Battery(Agent *agent)
    : Module(agent)
{
    QDBusConnection::systemBus().connect(UPOWER, UPOWER_DEVICE, PROPS, "PropertiesChanged", this, SLOT(onChanged()));
}

void Battery::onChanged()
{
    report(false);
}

void Battery::report(bool always)
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!dbusProperty(bus, UPOWER, UPOWER_DEVICE, "org.freedesktop.UPower.Device", "IsPresent").toBool()) {
        return;
    }
    const int level = qRound(dbusProperty(bus, UPOWER, UPOWER_DEVICE, "org.freedesktop.UPower.Device", "Percentage").toDouble());
    // UPower's states: 1 charging, 4 fully charged, 5 pending charge.
    const uint state = dbusProperty(bus, UPOWER, UPOWER_DEVICE, "org.freedesktop.UPower.Device", "State").toUInt();
    const bool charging = state == 1 || state == 4 || state == 5;
    if (!always && level == m_level && charging == m_charging) {
        return;
    }
    // KDE Connect's threshold event 1 is "battery low", at 15%.
    const bool crossedLow = !charging && level <= 15 && (m_level < 0 || m_level > 15);
    m_level = level;
    m_charging = charging;
    if (agent()->featureOn(feature())) {
        agent()->send("kdeconnect.battery", {{"currentCharge", level}, {"isCharging", charging}, {"thresholdEvent", crossedLow ? 1 : 0}});
    }
}

namespace {
const QString MM = QStringLiteral("org.freedesktop.ModemManager1");
const QString MM_PATH = QStringLiteral("/org/freedesktop/ModemManager1");
const QString MM_MODEM = QStringLiteral("org.freedesktop.ModemManager1.Modem");

// KDE Connect's names for the radio, from ModemManager's access technology
// bits, newest first.
QString networkType(uint tech)
{
    if (tech & (1u << 15)) return QStringLiteral("5G");
    if (tech & ((1u << 14) | (1u << 16) | (1u << 17))) return QStringLiteral("LTE");
    if (tech & ((1u << 6) | (1u << 7) | (1u << 8) | (1u << 9))) return QStringLiteral("HSPA");
    if (tech & (1u << 5)) return QStringLiteral("UMTS");
    if (tech & ((1u << 11) | (1u << 12) | (1u << 13))) return QStringLiteral("CDMA2000");
    if (tech & (1u << 10)) return QStringLiteral("CDMA");
    if (tech & (1u << 4)) return QStringLiteral("EDGE");
    if (tech & (1u << 3)) return QStringLiteral("GPRS");
    if (tech & ((1u << 1) | (1u << 2))) return QStringLiteral("GSM");
    return QStringLiteral("Unknown");
}
} // namespace

Connectivity::Connectivity(Agent *agent)
    : Module(agent)
{
    // Any modem's properties (an empty path matches every object), and
    // modems coming and going.
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(MM, QString(), PROPS, "PropertiesChanged", this, SLOT(onChanged()));
    bus.connect(MM, MM_PATH, "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", this, SLOT(onChanged()));
    bus.connect(MM, MM_PATH, "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved", this, SLOT(onChanged()));
    m_settle.setSingleShot(true);
    m_settle.setInterval(3000);
    connect(&m_settle, &QTimer::timeout, this, [this] { report(false); });
}

void Connectivity::onChanged()
{
    if (!m_settle.isActive()) {
        m_settle.start();
    }
}

void Connectivity::report(bool always)
{
    QDBusConnection bus = QDBusConnection::systemBus();
    QDBusMessage call = QDBusMessage::createMethodCall(MM, MM_PATH, "org.freedesktop.DBus.ObjectManager", "GetManagedObjects");
    const QDBusMessage reply = bus.call(call, QDBus::Block, 1500);
    QJsonObject strengths;
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
        const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
        QMap<QDBusObjectPath, QMap<QString, QVariantMap>> objects;
        arg >> objects;
        int sub = 0;
        for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
            const QVariantMap modem = it.value().value(MM_MODEM);
            // MM_MODEM_STATE_REGISTERED is 8; below it there is no network.
            if (modem.isEmpty() || modem.value("State").toInt() < 8) {
                continue;
            }
            const QDBusArgument quality = modem.value("SignalQuality").value<QDBusArgument>();
            uint percent = 0;
            bool recent = false;
            quality.beginStructure();
            quality >> percent >> recent;
            quality.endStructure();
            const int bars = percent >= 70 ? 4 : percent >= 50 ? 3 : percent >= 30 ? 2 : percent >= 10 ? 1 : 0;
            strengths.insert(QString::number(sub++),
                             QJsonObject{{"networkType", networkType(modem.value("AccessTechnologies").toUInt())},
                                         {"signalStrength", bars}});
        }
    }
    if (strengths.isEmpty() && m_last.isEmpty()) {
        return;
    }
    if (!always && strengths == m_last) {
        return;
    }
    m_last = strengths;
    if (agent()->featureOn(feature())) {
        agent()->send("kdeconnect.connectivity_report", {{"signalStrengths", strengths}});
    }
}

FindMyPhone::FindMyPhone(Agent *agent)
    : Module(agent)
{
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(30 * 1000);
    connect(&m_timeout, &QTimer::timeout, this, &FindMyPhone::stop);
    QDBusConnection::sessionBus().connect("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                                          "org.freedesktop.Notifications", "ActionInvoked", this,
                                          SLOT(onAction(uint, QString)));
}

void FindMyPhone::received(qint64, const QString &, const QJsonObject &)
{
    stop();
    // feedbackd's "important" hint rings through silent and Do not
    // disturb, as an alarm does.
    QDBusMessage msg = QDBusMessage::createMethodCall("org.sigxcpu.Feedback", "/org/sigxcpu/Feedback",
                                                      "org.sigxcpu.Feedback", "TriggerFeedback");
    msg << QStringLiteral("org.wildos.Link") << QStringLiteral("alarm-clock-elapsed")
        << QVariantMap{{"important", QVariant::fromValue(QDBusVariant(true))}} << 30;
    const QDBusReply<uint> reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000);
    m_feedback = reply.isValid() ? reply.value() : 0;
    m_notification = notify(QObject::tr("%1 is ringing this phone").arg(agent()->deviceName()), QString(),
                            {QStringLiteral("stop"), QObject::tr("Stop")});
    m_timeout.start();
}

void FindMyPhone::onAction(uint id, const QString &)
{
    if (id == m_notification && m_notification != 0) {
        stop();
    }
}

void FindMyPhone::stop()
{
    m_timeout.stop();
    if (m_feedback != 0) {
        QDBusMessage msg = QDBusMessage::createMethodCall("org.sigxcpu.Feedback", "/org/sigxcpu/Feedback",
                                                          "org.sigxcpu.Feedback", "EndFeedback");
        msg << m_feedback;
        QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
        m_feedback = 0;
    }
    if (m_notification != 0) {
        QDBusMessage msg = QDBusMessage::createMethodCall("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                                                          "org.freedesktop.Notifications", "CloseNotification");
        msg << m_notification;
        QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
        m_notification = 0;
    }
}

Media::Media(Agent *agent)
    : Module(agent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(QString(), MPRIS_PATH, PROPS, "PropertiesChanged", this, SLOT(onPropertiesChanged(QString, QVariantMap, QStringList)));
    bus.connect("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameOwnerChanged", this,
                SLOT(onNameOwnerChanged(QString, QString, QString)));
}

QStringList Media::players() const
{
    QStringList out;
    const QDBusReply<QStringList> names = QDBusConnection::sessionBus().interface()->registeredServiceNames();
    for (const QString &name : names.value()) {
        if (name.startsWith(MPRIS_PREFIX)) {
            const QString identity = dbusProperty(QDBusConnection::sessionBus(), name, MPRIS_PATH, "org.mpris.MediaPlayer2", "Identity").toString();
            out << (identity.isEmpty() ? name.mid(MPRIS_PREFIX.size()) : identity);
        }
    }
    return out;
}

QString Media::serviceOf(const QString &player) const
{
    const QDBusReply<QStringList> names = QDBusConnection::sessionBus().interface()->registeredServiceNames();
    for (const QString &name : names.value()) {
        if (!name.startsWith(MPRIS_PREFIX)) {
            continue;
        }
        const QString identity = dbusProperty(QDBusConnection::sessionBus(), name, MPRIS_PATH, "org.mpris.MediaPlayer2", "Identity").toString();
        if (identity == player || name.mid(MPRIS_PREFIX.size()) == player) {
            return name;
        }
    }
    return {};
}

void Media::sendList()
{
    if (agent()->featureOn(feature())) {
        agent()->send("kdeconnect.mpris", {{"playerList", QJsonArray::fromStringList(players())}, {"supportAlbumArtPayload", false}});
    }
}

void Media::sendNowPlaying(const QString &player)
{
    const QString service = serviceOf(player);
    if (service.isEmpty()) {
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    QDBusMessage msg = QDBusMessage::createMethodCall(service, MPRIS_PATH, PROPS, "GetAll");
    msg << MPRIS_PLAYER;
    const QDBusReply<QVariantMap> reply = bus.call(msg, QDBus::Block, 1500);
    if (!reply.isValid()) {
        return;
    }
    const QVariantMap p = reply.value();
    QVariantMap meta;
    const QVariant m = p.value("Metadata");
    if (m.userType() == qMetaTypeId<QDBusArgument>()) {
        m.value<QDBusArgument>() >> meta;
    } else {
        meta = m.toMap();
    }
    const QString artist = meta.value("xesam:artist").toStringList().join(QStringLiteral(", "));
    agent()->send("kdeconnect.mpris",
                  {{"player", player}, {"title", meta.value("xesam:title").toString()}, {"artist", artist},
                   {"album", meta.value("xesam:album").toString()},
                   {"isPlaying", p.value("PlaybackStatus").toString() == QLatin1String("Playing")},
                   {"length", meta.value("mpris:length").toLongLong() / 1000}, {"pos", p.value("Position").toLongLong() / 1000},
                   {"volume", qRound(p.value("Volume", 1.0).toDouble() * 100)},
                   {"canPause", p.value("CanPause").toBool()}, {"canPlay", p.value("CanPlay").toBool()},
                   {"canGoNext", p.value("CanGoNext").toBool()}, {"canGoPrevious", p.value("CanGoPrevious").toBool()},
                   {"canSeek", p.value("CanSeek").toBool()}});
}

void Media::received(qint64, const QString &, const QJsonObject &body)
{
    if (body.value("requestPlayerList").toBool()) {
        sendList();
    }
    const QString player = body.value("player").toString();
    if (player.isEmpty()) {
        return;
    }
    const QString service = serviceOf(player);
    if (service.isEmpty()) {
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    static const QStringList actions = {"Play", "Pause", "PlayPause", "Stop", "Next", "Previous"};
    const QString action = body.value("action").toString();
    if (actions.contains(action)) {
        bus.call(QDBusMessage::createMethodCall(service, MPRIS_PATH, MPRIS_PLAYER, action), QDBus::NoBlock);
    }
    if (body.contains("setVolume")) {
        QDBusMessage msg = QDBusMessage::createMethodCall(service, MPRIS_PATH, PROPS, "Set");
        msg << MPRIS_PLAYER << QStringLiteral("Volume") << QVariant::fromValue(QDBusVariant(body.value("setVolume").toDouble() / 100.0));
        bus.call(msg, QDBus::NoBlock);
    }
    if (body.contains("Seek")) {
        QDBusMessage msg = QDBusMessage::createMethodCall(service, MPRIS_PATH, MPRIS_PLAYER, "Seek");
        msg << qlonglong(body.value("Seek").toDouble());
        bus.call(msg, QDBus::NoBlock);
    }
    if (body.contains("SetPosition")) {
        const QVariant track = dbusProperty(bus, service, MPRIS_PATH, MPRIS_PLAYER, "Metadata");
        QVariantMap meta;
        if (track.userType() == qMetaTypeId<QDBusArgument>()) {
            track.value<QDBusArgument>() >> meta;
        }
        QDBusMessage msg = QDBusMessage::createMethodCall(service, MPRIS_PATH, MPRIS_PLAYER, "SetPosition");
        msg << QVariant::fromValue(meta.value("mpris:trackid").value<QDBusObjectPath>())
            << qlonglong(body.value("SetPosition").toDouble() * 1000);
        bus.call(msg, QDBus::NoBlock);
    }
    if (body.value("requestNowPlaying").toBool() || !action.isEmpty()) {
        sendNowPlaying(player);
    }
}

void Media::onPropertiesChanged(const QString &iface, const QVariantMap &, const QStringList &)
{
    if (iface != MPRIS_PLAYER || !agent()->featureOn(feature())) {
        return;
    }
    // The signal does not say which player; tell the computer about each.
    for (const QString &player : players()) {
        sendNowPlaying(player);
    }
}

void Media::onNameOwnerChanged(const QString &name, const QString &, const QString &)
{
    if (name.startsWith(MPRIS_PREFIX)) {
        sendList();
    }
}

Hotspot::Hotspot(Agent *agent)
    : Module(agent)
{
}

void Hotspot::received(qint64, const QString &, const QJsonObject &body)
{
    const bool enable = body.value("enable").toBool(true);
    // The same NetworkManager "Hotspot" connection Settings and the
    // pull-down tile use.
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p, enable](int code) {
        p->deleteLater();
        if (code != 0 && enable) {
            QProcess *make = new QProcess(this);
            connect(make, &QProcess::finished, this, [this, make] {
                make->deleteLater();
                state(true);
            });
            make->start("nmcli", {"device", "wifi", "hotspot"});
            return;
        }
        state(enable);
    });
    p->start("nmcli", enable ? QStringList{"connection", "up", "Hotspot"} : QStringList{"connection", "down", "Hotspot"});
}

void Hotspot::state(bool withSecret)
{
    QProcess active;
    active.start("nmcli", {"-t", "-f", "NAME", "connection", "show", "--active"});
    active.waitForFinished(3000);
    const bool on = QString::fromUtf8(active.readAllStandardOutput()).split('\n').contains(QStringLiteral("Hotspot"));
    QJsonObject body{{"enabled", on}};
    // The name and password only in answer to the computer's request
    // (Protocol v1: once, only to that request).
    if (withSecret && on) {
        QProcess show;
        show.start("nmcli", {"-s", "-g", "802-11-wireless.ssid,802-11-wireless-security.key-mgmt,802-11-wireless-security.psk",
                             "connection", "show", "Hotspot"});
        show.waitForFinished(3000);
        const QStringList lines = QString::fromUtf8(show.readAllStandardOutput()).split('\n');
        const QString keyMgmt = lines.value(1).trimmed();
        body.insert("ssid", lines.value(0));
        body.insert("security", keyMgmt == QLatin1String("sae") ? QStringLiteral("sae")
                                : keyMgmt.isEmpty() || keyMgmt == QLatin1String("none") ? QStringLiteral("open")
                                                                                        : QStringLiteral("wpa2"));
        if (!lines.value(2).isEmpty()) {
            body.insert("password", lines.value(2));
        }
    }
    agent()->send("wildos.hotspot.state", body);
}

void Lock::received(qint64, const QString &type, const QJsonObject &)
{
    // The shell's screensaver locks the session; it never asks why, and a
    // duress lock is never written to the log.
    QDBusConnection::sessionBus().call(
        QDBusMessage::createMethodCall("org.gnome.ScreenSaver", "/org/gnome/ScreenSaver", "org.gnome.ScreenSaver", "Lock"),
        QDBus::NoBlock);
    if (type == QLatin1String("wildos.lock.request")) {
        qInfo("wild-link-agent: locked from %s", qPrintable(agent()->deviceName()));
    }
}
