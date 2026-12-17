#include "network.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

#include <algorithm>

namespace {
const QString NM = "org.freedesktop.NetworkManager";
const QString NM_PATH = "/org/freedesktop/NetworkManager";
const QString NM_SETTINGS = "/org/freedesktop/NetworkManager/Settings";
const QString PROPS = "org.freedesktop.DBus.Properties";
const QString DEVICE = "org.freedesktop.NetworkManager.Device";
const QString WIRELESS = "org.freedesktop.NetworkManager.Device.Wireless";
const QString AP = "org.freedesktop.NetworkManager.AccessPoint";
const QString RFKILL = "org.gnome.SettingsDaemon.Rfkill";
const QString RFKILL_PATH = "/org/gnome/SettingsDaemon/Rfkill";

enum DeviceType { Ethernet = 1, Wifi = 2, Modem = 8 };
// NM_802_11_AP_SEC_* key management bits in an access point's WpaFlags and
// RsnFlags.
enum ApKeyMgmt { KeyPsk = 0x100, Key8021x = 0x200, KeySae = 0x400, KeyOwe = 0x800, KeyEapSuiteB = 0x2000 };

// How a network asks to be joined, from what its access point offers:
// open, owe (encrypted without a password), psk (WPA2, or WPA2 and WPA3),
// sae (WPA3 only) or eap (enterprise).
QString securityOf(uint flags, uint wpa, uint rsn)
{
    const uint keys = wpa | rsn;
    if (keys & (Key8021x | KeyEapSuiteB)) {
        return QStringLiteral("eap");
    }
    if ((keys & KeySae) && !(keys & KeyPsk)) {
        return QStringLiteral("sae");
    }
    if (keys & KeyPsk) {
        return QStringLiteral("psk");
    }
    if (keys & KeyOwe) {
        return QStringLiteral("owe");
    }
    // A privacy bit with no WPA at all is WEP, which NetworkManager joins
    // with a key like a password; it is treated as one.
    return (flags & 0x1) ? QStringLiteral("psk") : QStringLiteral("open");
}
enum DeviceState { Prepare = 40, IpConfig = 70, Activated = 100 };
// NM_DEVICE_STATE_REASON values that mean the password was wrong: no or bad
// secrets, and the supplicant giving up on the handshake.
static bool isAuthFailure(uint reason)
{
    return reason == 7 || reason == 8 || reason == 9 || reason == 10 || reason == 11;
}

using NMSettings = QMap<QString, QVariantMap>;

// Plain messages, not QDBusInterface: each QDBusInterface introspects its
// object first, one more blocking round trip on the GUI thread. refresh()
// runs at start and whenever NetworkManager reports a change, which during
// a scan is every few hundred milliseconds, and asked about every access
// point in range one property at a time: the Wi-Fi page and opening it
// from the shell's tile stalled on it.
QDBusMessage nmCall(const QString &path, const QString &iface, const QString &method,
                    const QVariantList &args = {})
{
    QDBusMessage msg = QDBusMessage::createMethodCall(NM, path, iface, method);
    msg.setArguments(args);
    return QDBusConnection::systemBus().call(msg, QDBus::Block, 5000);
}

QVariant prop(const QString &path, const QString &iface, const QString &name)
{
    QDBusReply<QDBusVariant> r = nmCall(path, PROPS, "Get", {iface, name});
    return r.isValid() ? r.value().variant() : QVariant();
}

// Every property of one interface of an object, in one round trip.
QVariantMap props(const QString &path, const QString &iface)
{
    const QDBusMessage r = nmCall(path, PROPS, "GetAll", {iface});
    QVariantMap out;
    if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) {
        r.arguments().first().value<QDBusArgument>() >> out;
    }
    return out;
}

QString pathOf(const QVariant &v)
{
    return v.value<QDBusObjectPath>().path();
}
} // namespace


Network::Network(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<NMSettings>();
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(250);
    connect(&m_refresh, &QTimer::timeout, this, &Network::refresh);
    // Any property change anywhere in NetworkManager: device states, access
    // points coming and going, the radio switch.
    QDBusConnection::systemBus().connect(NM, QString(), PROPS, "PropertiesChanged", this,
                                         SLOT(scheduleRefresh()));
    QDBusConnection::systemBus().connect(NM, QString(), WIRELESS, "AccessPointAdded", this,
                                         SLOT(scheduleRefresh()));
    QDBusConnection::systemBus().connect(NM, QString(), WIRELESS, "AccessPointRemoved", this,
                                         SLOT(scheduleRefresh()));
    QDBusConnection::sessionBus().connect(RFKILL, RFKILL_PATH, PROPS, "PropertiesChanged", this,
                                          SLOT(refreshAirplane()));
    refresh();
    refreshAirplane();
}

void Network::refreshAirplane()
{
    QDBusMessage msg = QDBusMessage::createMethodCall(RFKILL, RFKILL_PATH, PROPS, "Get");
    msg.setArguments({RFKILL, QStringLiteral("AirplaneMode")});
    QDBusReply<QDBusVariant> r = QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000);
    const bool on = r.isValid() && r.value().variant().toBool();
    if (on != m_airplane) {
        m_airplane = on;
        emit airplaneChanged();
    }
}

void Network::setAirplaneMode(bool on)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(RFKILL, RFKILL_PATH, PROPS, "Set");
    msg.setArguments({RFKILL, QStringLiteral("AirplaneMode"), QVariant::fromValue(QDBusVariant(on))});
    QDBusConnection::sessionBus().asyncCall(msg);
    m_airplane = on;
    emit airplaneChanged();
}

void Network::setMobileData(bool on)
{
    QDBusInterface props(NM, NM_PATH, PROPS, QDBusConnection::systemBus());
    QDBusReply<void> r = props.call("Set", NM, "WwanEnabled", QVariant::fromValue(QDBusVariant(on)));
    if (!r.isValid()) {
        setError(r.error().message());
    }
    scheduleRefresh();
}

void Network::scheduleRefresh()
{
    if (!m_refresh.isActive()) {
        m_refresh.start();
    }
}

void Network::refresh()
{
    const QVariantMap nm = props(NM_PATH, NM);
    m_wifiEnabled = nm.value("WirelessEnabled").toBool();
    m_wifiHardware = nm.value("WirelessHardwareEnabled").toBool();
    m_wwanEnabled = nm.value("WwanEnabled").toBool();
    m_hasModem = false;
    const uint nmState = nm.value("State").toUInt();
    m_online = nmState >= 60; // NM_STATE_CONNECTED_SITE and up

    m_wifiDevice.clear();
    m_wired = false;
    m_other.clear();
    QString activeAp;
    qlonglong lastScan = -1;
    m_connectingSsid.clear();
    m_connectStage = 0;
    uint wifiReason = 0;
    QDBusReply<QList<QDBusObjectPath>> devices = nmCall(NM_PATH, NM, "GetDevices");
    // The Wi-Fi device: one NetworkManager manages, and of those the one
    // joining or joined. Broadcom's Wi-Fi Aware interface (aware_nmi0) is
    // listed first and never scans; it should be unmanaged, but when a
    // setting slipped and it was not, the page showed the networks with
    // none connected and first-run setup could not continue.
    QHash<QString, QVariantMap> devProps;
    QString wifiPick;
    if (devices.isValid()) {
        for (const QDBusObjectPath &d : devices.value()) {
            const QVariantMap dev = props(d.path(), DEVICE);
            devProps.insert(d.path(), dev);
            if (dev.value("DeviceType").toUInt() != Wifi || !dev.value("Managed").toBool()) {
                continue;
            }
            if (wifiPick.isEmpty() || dev.value("State").toUInt() >= Prepare) {
                wifiPick = d.path();
            }
            if (dev.value("State").toUInt() >= Prepare) {
                break;
            }
        }
    }
    if (devices.isValid()) {
        for (const QDBusObjectPath &d : devices.value()) {
            const QVariantMap dev = devProps.value(d.path());
            const uint type = dev.value("DeviceType").toUInt();
            const uint state = dev.value("State").toUInt();
            const bool managed = dev.value("Managed").toBool();
            if (type == Wifi && d.path() == wifiPick) {
                m_wifiDevice = d.path();
                const QVariantMap wireless = props(d.path(), WIRELESS);
                lastScan = wireless.value("LastScan").toLongLong();
                if (state == Activated) {
                    activeAp = pathOf(wireless.value("ActiveAccessPoint"));
                } else if (state >= Prepare && state < Activated) {
                    const QString ac = pathOf(dev.value("ActiveConnection"));
                    if (!ac.isEmpty() && ac != "/") {
                        m_connectingSsid = prop(ac, "org.freedesktop.NetworkManager.Connection.Active", "Id").toString();
                    }
                    m_connectStage = state >= IpConfig ? 2 : 1;
                }
                // StateReason is a (state, reason) struct.
                const QDBusArgument why = dev.value("StateReason").value<QDBusArgument>();
                if (why.currentType() == QDBusArgument::StructureType) {
                    uint s = 0;
                    why.beginStructure();
                    why >> s >> wifiReason;
                    why.endStructure();
                }
            } else if (type == Ethernet || type == Modem) {
                const bool up = state == Activated;
                if (type == Ethernet && up) {
                    m_wired = true;
                }
                if (type == Modem && managed) {
                    m_hasModem = true;
                }
                if (managed) {
                    m_other.append(QVariantMap{
                        {"kind", type == Ethernet ? "wired" : "mobile"},
                        {"name", type == Ethernet ? tr("Wired connection") : tr("Mobile data")},
                        {"connected", up},
                    });
                }
            }
        }
    }

    // Saved Wi-Fi connections, by SSID.
    m_saved.clear();
    QDBusReply<QList<QDBusObjectPath>> conns = nmCall(NM_SETTINGS, NM + ".Settings", "ListConnections");
    if (conns.isValid()) {
        for (const QDBusObjectPath &c : conns.value()) {
            QDBusReply<NMSettings> s = nmCall(c.path(), NM + ".Settings.Connection", "GetSettings");
            if (!s.isValid()) {
                continue;
            }
            const QVariantMap wifi = s.value().value("802-11-wireless");
            const QByteArray ssid = wifi.value("ssid").toByteArray();
            if (!ssid.isEmpty()) {
                m_saved.insert(QString::fromUtf8(ssid), c.path());
            }
        }
    }

    // Access points, strongest first, one entry per network name.
    m_connectedSsid.clear();
    QHash<QString, QVariantMap> bySsid;
    if (!m_wifiDevice.isEmpty() && m_wifiEnabled) {
        QDBusReply<QList<QDBusObjectPath>> aps = nmCall(m_wifiDevice, WIRELESS, "GetAllAccessPoints");
        m_scanning = lastScan == 0;
        if (aps.isValid()) {
            for (const QDBusObjectPath &ap : aps.value()) {
                const QVariantMap p = props(ap.path(), AP);
                const QString ssid = QString::fromUtf8(p.value("Ssid").toByteArray());
                if (ssid.isEmpty()) {
                    continue;
                }
                const int strength = p.value("Strength").toUInt();
                const uint rsn = p.value("RsnFlags").toUInt();
                const QString security = securityOf(p.value("Flags").toUInt(), p.value("WpaFlags").toUInt(), rsn);
                const bool secure = security != "open" && security != "owe";
                // Offered alongside WPA2: the person may insist on WPA3.
                const bool wpa3 = (rsn & KeySae) != 0;
                const bool active = ap.path() == activeAp;
                if (active) {
                    m_connectedSsid = ssid;
                }
                QVariantMap &n = bySsid[ssid];
                if (n.isEmpty() || n.value("strength").toInt() < strength || active) {
                    n = {{"ssid", ssid}, {"strength", strength}, {"secure", secure},
                         {"security", security}, {"wpa3", wpa3},
                         {"active", active || n.value("active").toBool()},
                         {"saved", m_saved.contains(ssid)}};
                }
            }
        }
    }
    QVariantList list;
    for (const QVariantMap &n : bySsid) {
        list.append(n);
    }
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        const auto ma = a.toMap(), mb = b.toMap();
        if (ma.value("active").toBool() != mb.value("active").toBool()) {
            return ma.value("active").toBool();
        }
        return ma.value("strength").toInt() > mb.value("strength").toInt();
    });
    m_networks = list;

    // Following a join this page started: done once it is connected, failed
    // once the device has been through the join and dropped out of it.
    if (!m_joinSsid.isEmpty()) {
        if (m_connectedSsid == m_joinSsid) {
            m_joinSsid.clear();
        } else if (m_connectingSsid == m_joinSsid) {
            m_joinSeen = true;
        } else if (m_joinSeen && m_connectingSsid.isEmpty()) {
            m_failedSsid = m_joinSsid;
            m_failedMessage = !isAuthFailure(wifiReason) ? tr("Couldn't connect, try again")
                : m_joinEnterprise ? tr("Incorrect user name or password, or the server was not trusted")
                                   : tr("Incorrect password, try again");
            m_joinSsid.clear();
        }
    }
    emit changed();
}

QString Network::summary() const
{
    if (!m_connectedSsid.isEmpty()) {
        return tr("Connected to %1").arg(m_connectedSsid);
    }
    if (!m_connectingSsid.isEmpty()) {
        return tr("Joining %1").arg(m_connectingSsid);
    }
    if (m_wired) {
        return tr("Connected by cable");
    }
    if (wifiAvailable() && !m_wifiEnabled) {
        return tr("Wi-Fi is off");
    }
    if (!wifiAvailable()) {
        return tr("No Wi-Fi on this phone");
    }
    return tr("Not connected");
}

void Network::setWifiEnabled(bool on)
{
    QDBusInterface props(NM, NM_PATH, PROPS, QDBusConnection::systemBus());
    QDBusReply<void> r = props.call("Set", NM, "WirelessEnabled", QVariant::fromValue(QDBusVariant(on)));
    if (!r.isValid()) {
        setError(r.error().message());
    }
    m_wifiEnabled = on;
    emit changed();
    scheduleRefresh();
}

void Network::scan()
{
    if (m_wifiDevice.isEmpty()) {
        return;
    }
    QDBusInterface wireless(NM, m_wifiDevice, WIRELESS, QDBusConnection::systemBus());
    wireless.asyncCall("RequestScan", QVariantMap());
    m_scanning = true;
    emit changed();
    QTimer::singleShot(4000, this, &Network::refresh);
}

QString Network::savedConnectionFor(const QString &ssid) const
{
    return m_saved.value(ssid);
}

bool Network::isSaved(const QString &ssid) const
{
    return m_saved.contains(ssid);
}

void Network::connectTo(const QString &ssid, const QString &password, bool hidden)
{
    QString security = password.isEmpty() ? QStringLiteral("open") : QStringLiteral("psk");
    for (const QVariant &n : m_networks) {
        if (n.toMap().value("ssid") == ssid) {
            const QString s = n.toMap().value("security").toString();
            // A WPA3-only network takes the password as SAE; an OWE one
            // needs no password at all.
            if (s == "owe" || (s == "sae" && !password.isEmpty())) {
                security = s;
            }
        }
    }
    join(ssid, {{"hidden", hidden}, {"security", security}, {"password", password}});
}

QStringList Network::certificateFiles() const
{
    QStringList out;
    for (const auto where : {QStandardPaths::DownloadLocation, QStandardPaths::DocumentsLocation}) {
        const QDir dir(QStandardPaths::writableLocation(where));
        for (const QFileInfo &f : dir.entryInfoList({"*.pem", "*.crt", "*.cer", "*.PEM", "*.CRT", "*.CER"}, QDir::Files,
                                                    QDir::Name)) {
            out << f.absoluteFilePath();
        }
    }
    return out;
}

void Network::join(const QString &ssid, const QVariantMap &o)
{
    if (m_wifiDevice.isEmpty()) {
        return;
    }
    const QString password = o.value("password").toString();
    const QString security = o.value("security", "psk").toString();
    const bool hidden = o.value("hidden").toBool();
    clearError();
    m_connectingSsid = ssid;
    m_connectStage = 1;
    m_joinSsid = ssid;
    m_joinSeen = false;
    m_joinEnterprise = security == "eap";
    m_failedSsid.clear();
    m_failedMessage.clear();
    emit changed();
    QDBusInterface nm(NM, NM_PATH, NM, QDBusConnection::systemBus());
    const QString saved = savedConnectionFor(ssid);
    QDBusPendingCall call = QDBusPendingCall::fromCompletedCall(QDBusMessage());
    if (!saved.isEmpty() && password.isEmpty() && security != "eap") {
        call = nm.asyncCall("ActivateConnection", QVariant::fromValue(QDBusObjectPath(saved)),
                            QVariant::fromValue(QDBusObjectPath(m_wifiDevice)),
                            QVariant::fromValue(QDBusObjectPath("/")));
    } else {
        if (!saved.isEmpty()) {
            // A new password for a saved network: replace the old entry.
            QDBusInterface conn(NM, saved, NM + ".Settings.Connection", QDBusConnection::systemBus());
            conn.call("Delete");
        }
        NMSettings s;
        s["connection"] = QVariantMap{{"type", "802-11-wireless"}, {"id", ssid}};
        s["802-11-wireless"] = QVariantMap{{"ssid", ssid.toUtf8()}, {"mode", "infrastructure"}};
        if (hidden) {
            s["802-11-wireless"]["hidden"] = true;
        }
        if (security == "psk" || security == "sae") {
            s["802-11-wireless-security"] = QVariantMap{{"key-mgmt", security == "sae" ? "sae" : "wpa-psk"},
                                                        {"psk", password}};
        } else if (security == "owe") {
            s["802-11-wireless-security"] = QVariantMap{{"key-mgmt", "owe"}};
        } else if (security == "eap") {
            s["802-11-wireless-security"] = QVariantMap{{"key-mgmt", "wpa-eap"}};
            QVariantMap x{{"eap", QStringList{o.value("eap").toString() == "ttls" ? "ttls" : "peap"}},
                          {"identity", o.value("identity").toString()},
                          {"password", password},
                          {"phase2-auth", "mschapv2"}};
            const QString anon = o.value("anonymousIdentity").toString().trimmed();
            if (!anon.isEmpty()) {
                x["anonymous-identity"] = anon;
            }
            const QString ca = o.value("caCert", "system").toString();
            if (ca == "system") {
                x["system-ca-certs"] = true;
            } else if (ca != "none") {
                // NetworkManager takes a certificate path as a file:// URI,
                // NUL-terminated, in a byte array.
                x["ca-cert"] = QByteArray("file://" + QFile::encodeName(ca) + '\0');
            }
            const QString domain = o.value("domain").toString().trimmed();
            if (ca != "none" && !domain.isEmpty()) {
                x["domain-suffix-match"] = domain;
            }
            s["802-1x"] = x;
        }
        call = nm.asyncCall("AddAndActivateConnection", QVariant::fromValue(s),
                            QVariant::fromValue(QDBusObjectPath(m_wifiDevice)),
                            QVariant::fromValue(QDBusObjectPath("/")));
    }
    auto *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, ssid](QDBusPendingCallWatcher *w) {
        if (w->isError()) {
            m_connectingSsid.clear();
            m_joinSsid.clear();
            m_failedSsid = ssid;
            m_failedMessage = tr("Couldn't connect, try again");
            setError(w->error().message());
            emit connectFailed(ssid, w->error().message());
        }
        w->deleteLater();
        scheduleRefresh();
    });
}

void Network::disconnectWifi()
{
    if (m_wifiDevice.isEmpty()) {
        return;
    }
    QDBusInterface dev(NM, m_wifiDevice, DEVICE, QDBusConnection::systemBus());
    dev.asyncCall("Disconnect");
    scheduleRefresh();
}

void Network::forget(const QString &ssid)
{
    const QString saved = savedConnectionFor(ssid);
    if (saved.isEmpty()) {
        return;
    }
    QDBusInterface conn(NM, saved, NM + ".Settings.Connection", QDBusConnection::systemBus());
    QDBusReply<void> r = conn.call("Delete");
    if (!r.isValid()) {
        setError(r.error().message());
    }
    scheduleRefresh();
}

void Network::setError(const QString &message)
{
    m_error = message;
    emit errorChanged();
}

void Network::clearError()
{
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit errorChanged();
    }
}

// An aa{sv} property or setting (NetworkManager's address and nameserver
// data) as a list of maps.
static QList<QVariantMap> mapList(const QVariant &v)
{
    QList<QVariantMap> out;
    if (v.canConvert<QDBusArgument>()) {
        const QDBusArgument arg = v.value<QDBusArgument>();
        arg.beginArray();
        while (!arg.atEnd()) {
            QVariantMap m;
            arg >> m;
            out.append(m);
        }
        arg.endArray();
    } else {
        for (const QVariant &e : v.toList()) {
            out.append(e.toMap());
        }
    }
    return out;
}

static QString maskOf(int prefix)
{
    const quint32 m = prefix <= 0 ? 0 : 0xffffffffu << (32 - qMin(prefix, 32));
    return QStringLiteral("%1.%2.%3.%4").arg(m >> 24).arg((m >> 16) & 255).arg((m >> 8) & 255).arg(m & 255);
}

static int prefixOf(const QString &mask)
{
    int bits = 0;
    for (const QString &part : mask.split('.')) {
        bits += qPopulationCount(static_cast<quint8>(part.toUInt()));
    }
    return bits > 0 ? bits : 24;
}

QVariantMap Network::details(const QString &ssid) const
{
    QVariantMap out{{"saved", false}, {"connected", ssid == m_connectedSsid}, {"ipManual", false},
                    {"dnsManual", false}, {"dns", QStringList()}, {"privateMac", true}};
    const QString saved = m_saved.value(ssid);
    if (!saved.isEmpty()) {
        QDBusInterface conn(NM, saved, NM + ".Settings.Connection", QDBusConnection::systemBus());
        QDBusReply<NMSettings> s = conn.call("GetSettings");
        if (s.isValid()) {
            out["saved"] = true;
            const QVariantMap ip4 = s.value().value("ipv4");
            out["ipManual"] = ip4.value("method").toString() == "manual";
            const auto addrs = mapList(ip4.value("address-data"));
            if (!addrs.isEmpty() && out["ipManual"].toBool()) {
                out["address"] = addrs.first().value("address").toString();
                out["mask"] = maskOf(addrs.first().value("prefix").toInt());
                out["router"] = ip4.value("gateway").toString();
            }
            out["dnsManual"] = ip4.value("ignore-auto-dns").toBool();
            QStringList dns;
            for (const QVariant &d : ip4.value("dns-data").toList()) {
                dns.append(d.toString());
            }
            if (out["dnsManual"].toBool()) {
                out["dns"] = dns;
            }
            const QString cloned = s.value().value("802-11-wireless").value("cloned-mac-address").toString();
            out["privateMac"] = cloned.isEmpty() ? true : (cloned == "random" || cloned == "stable");
        }
    }
    if (!m_wifiDevice.isEmpty()) {
        out["mac"] = prop(m_wifiDevice, DEVICE, "HwAddress").toString().toLower();
        if (!out["privateMac"].toBool()) {
            const QString perm = prop(m_wifiDevice, WIRELESS, "PermHwAddress").toString().toLower();
            if (!perm.isEmpty()) {
                out["mac"] = perm;
            }
        }
        // Whether the address in use really is a private one (locally
        // administered). Some Wi-Fi drivers refuse a new address, and the
        // Pixel's bcmdhd keeps its own whatever the setting says.
        bool ok = false;
        const int first = out.value("mac").toString().left(2).toInt(&ok, 16);
        out["macPrivate"] = ok && (first & 0x02);
    }
    if (out["connected"].toBool() && !m_wifiDevice.isEmpty()) {
        const QString ip4 = prop(m_wifiDevice, DEVICE, "Ip4Config").value<QDBusObjectPath>().path();
        if (!ip4.isEmpty() && ip4 != "/") {
            const auto addrs = mapList(prop(ip4, NM + ".IP4Config", "AddressData"));
            if (!addrs.isEmpty()) {
                out["liveAddress"] = addrs.first().value("address").toString();
                out["liveMask"] = maskOf(addrs.first().value("prefix").toInt());
            }
            out["liveRouter"] = prop(ip4, NM + ".IP4Config", "Gateway").toString();
            QStringList dns;
            for (const QVariantMap &n : mapList(prop(ip4, NM + ".IP4Config", "NameserverData"))) {
                dns.append(n.value("address").toString());
            }
            out["liveDns"] = dns;
        }
        const QString ip6 = prop(m_wifiDevice, DEVICE, "Ip6Config").value<QDBusObjectPath>().path();
        if (!ip6.isEmpty() && ip6 != "/") {
            for (const QVariantMap &a : mapList(prop(ip6, NM + ".IP6Config", "AddressData"))) {
                const QString addr = a.value("address").toString();
                if (!addr.startsWith("fe80")) {
                    out["ipv6"] = addr;
                    break;
                }
            }
        }
    }
    return out;
}

void Network::saveDetails(const QString &ssid, const QVariantMap &v)
{
    const QString saved = m_saved.value(ssid);
    if (saved.isEmpty()) {
        setError(tr("Join the network first"));
        return;
    }
    QDBusInterface conn(NM, saved, NM + ".Settings.Connection", QDBusConnection::systemBus());
    QDBusReply<NMSettings> s = conn.call("GetSettings");
    const QString uuid = s.isValid() ? s.value().value("connection").value("uuid").toString() : QString();
    if (uuid.isEmpty()) {
        setError(tr("Could not read this network"));
        return;
    }
    QStringList args{"connection", "modify", uuid};
    if (v.value("ipManual").toBool()) {
        args << "ipv4.method" << "manual"
             << "ipv4.addresses" << QStringLiteral("%1/%2").arg(v.value("address").toString()).arg(prefixOf(v.value("mask").toString()))
             << "ipv4.gateway" << v.value("router").toString();
    } else {
        args << "ipv4.method" << "auto" << "ipv4.addresses" << "" << "ipv4.gateway" << "";
    }
    if (v.value("dnsManual").toBool()) {
        QStringList dns;
        for (const QVariant &d : v.value("dns").toList()) {
            if (!d.toString().trimmed().isEmpty()) {
                dns.append(d.toString().trimmed());
            }
        }
        args << "ipv4.dns" << dns.join(",") << "ipv4.ignore-auto-dns" << "yes";
    } else {
        args << "ipv4.dns" << "" << "ipv4.ignore-auto-dns" << "no";
    }
    args << "802-11-wireless.cloned-mac-address" << (v.value("privateMac").toBool() ? "stable" : "permanent");
    const bool reconnect = ssid == m_connectedSsid;
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p, uuid, reconnect](int code) {
        const QString err = QString::fromUtf8(p->readAllStandardError()).trimmed();
        p->deleteLater();
        if (code != 0) {
            setError(err.isEmpty() ? tr("Could not save") : err);
            return;
        }
        // The new address, DNS and MAC only take effect on a new connection.
        if (reconnect) {
            QProcess::startDetached("nmcli", {"connection", "up", uuid});
        }
        scheduleRefresh();
    });
    p->start("nmcli", args);
}
