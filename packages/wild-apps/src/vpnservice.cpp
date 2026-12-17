#include "vpnservice.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>

#include <unistd.h>

using NMSettings = QMap<QString, QVariantMap>;
Q_DECLARE_METATYPE(NMSettings)
Q_DECLARE_METATYPE(QList<QVariantMap>)

namespace
{

const char *NM = "org.freedesktop.NetworkManager";

QString user()
{
    return qEnvironmentVariable("USER");
}

// What this runtime keeps per person: which connection belongs to which app.
// Apps cannot reach it (it is outside every sandbox).
QString ownersFile()
{
    return QDir::homePath() + "/.local/share/wildos/vpn/owners.json";
}

// Read by the root lockdown script in wildos-mobile-base.
QString alwaysOnFile()
{
    return QDir::homePath() + "/.config/wildos/vpn.conf";
}

QString blobDir(const QString &uuid)
{
    return QDir::homePath() + "/.local/share/wildos/vpn/" + uuid;
}

struct Run
{
    int code = -1;
    QString out;
    QString err;
};

Run nmcli(const QStringList &args, int ms = 5000)
{
    QProcess p;
    p.start("nmcli", args);
    Run r;
    if (!p.waitForFinished(ms)) {
        p.kill();
        r.err = QStringLiteral("NetworkManager did not answer");
        return r;
    }
    r.code = p.exitCode();
    r.out = QString::fromUtf8(p.readAllStandardOutput());
    r.err = QString::fromUtf8(p.readAllStandardError()).trimmed();
    return r;
}

// nmcli -t escapes ':' in values as '\:'.
QStringList terse(const QString &line)
{
    QStringList out;
    QString cur;
    for (int i = 0; i < line.size(); ++i) {
        if (line[i] == '\\' && i + 1 < line.size()) {
            cur += line[++i];
        } else if (line[i] == ':') {
            out << cur;
            cur.clear();
        } else {
            cur += line[i];
        }
    }
    out << cur;
    return out;
}

bool writePrivate(const QString &path, const QByteArray &data)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    f.write(data);
    return f.commit();
}

struct Built
{
    NMSettings settings;
    QStringList ignored;
    QString error;
    QStringList endpoints; // address:port, for showing
};

// The root script re-reads vpn.conf and the connection's servers whenever
// this file is written (wildos-vpn-lockdown.path in wildos-mobile-base).
void pokeLockdown()
{
    QFile poke("/run/wildos-vpn/apply");
    if (poke.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        poke.write(QByteArray::number(::getuid()) + "\n");
    }
}

QVariantMap addressData(const QString &cidr)
{
    const QString a = cidr.section('/', 0, 0).trimmed();
    const bool v6 = a.contains(':');
    const uint prefix = cidr.contains('/') ? cidr.section('/', 1).toUInt() : (v6 ? 128 : 32);
    return {{"address", a}, {"prefix", prefix}};
}

// wg-quick's format, the fields NetworkManager has a place for. Commands
// (PreUp, PostUp and the rest) are never run, and Table and SaveConfig are
// not used; they are reported back as ignored.
Built wireguard(const QString &text, const QString &ifname)
{
    Built b;
    QVariantMap wg;
    QList<QVariantMap> peers;
    QVariantMap *peer = nullptr;
    QList<QVariantMap> v4, v6;
    QStringList dns4, dns6;
    QString section;
    for (const QString &raw : text.split('\n')) {
        const QString line = raw.section('#', 0, 0).trimmed();
        if (line.isEmpty()) {
            continue;
        }
        if (line.startsWith('[')) {
            section = line.toLower();
            if (section == u"[peer]") {
                peers.append(QVariantMap());
                peer = &peers.last();
            }
            continue;
        }
        const QString key = line.section('=', 0, 0).trimmed().toLower();
        const QString value = line.section('=', 1).trimmed();
        if (section == u"[interface]") {
            if (key == u"privatekey") {
                wg["private-key"] = value;
            } else if (key == u"listenport") {
                wg["listen-port"] = value.toUInt();
            } else if (key == u"mtu") {
                wg["mtu"] = value.toUInt();
            } else if (key == u"address") {
                for (const QString &a : value.split(',')) {
                    (a.contains(':') ? v6 : v4) << addressData(a);
                }
            } else if (key == u"dns") {
                for (const QString &d : value.split(',')) {
                    const QHostAddress h(d.trimmed());
                    if (!h.isNull()) {
                        (h.protocol() == QAbstractSocket::IPv6Protocol ? dns6 : dns4) << h.toString();
                    }
                }
            } else {
                b.ignored << line.section('=', 0, 0).trimmed();
            }
        } else if (section == u"[peer]" && peer) {
            if (key == u"publickey") {
                (*peer)["public-key"] = value;
            } else if (key == u"presharedkey") {
                (*peer)["preshared-key"] = value;
                (*peer)["preshared-key-flags"] = 0u;
            } else if (key == u"endpoint") {
                (*peer)["endpoint"] = value;
                b.endpoints << value;
            } else if (key == u"allowedips") {
                QStringList ips;
                for (const QString &a : value.split(',')) {
                    ips << a.trimmed();
                }
                (*peer)["allowed-ips"] = ips;
            } else if (key == u"persistentkeepalive") {
                (*peer)["persistent-keepalive"] = value.toUInt();
            }
        }
    }
    if (wg.value("private-key").toString().isEmpty() || peers.isEmpty()) {
        b.error = QStringLiteral("The WireGuard configuration has no private key or no peer.");
        return b;
    }
    wg["peers"] = QVariant::fromValue(peers);
    b.settings["connection"] = {{"type", "wireguard"}, {"interface-name", ifname}};
    b.settings["wireguard"] = wg;
    QVariantMap ip4{{"method", v4.isEmpty() ? "disabled" : "manual"}};
    if (!v4.isEmpty()) {
        ip4["address-data"] = QVariant::fromValue(v4);
        ip4["dns-data"] = dns4;
        // Send every name lookup to the tunnel's servers while it is up.
        ip4["dns-search"] = QStringList{"~"};
        ip4["dns-priority"] = -50;
    }
    QVariantMap ip6{{"method", v6.isEmpty() ? "disabled" : "manual"}};
    if (!v6.isEmpty()) {
        ip6["address-data"] = QVariant::fromValue(v6);
        ip6["dns-data"] = dns6;
    }
    b.settings["ipv4"] = ip4;
    b.settings["ipv6"] = ip6;
    return b;
}

// OpenVPN's .ovpn, translated to NetworkManager-openvpn's data keys
// (what its own importer does), with inline certificates written to files
// only the person can read. Anything that would run a program (up, down,
// script-security, plugin) is dropped.
Built openvpn(const QString &text, const QString &uuid)
{
    Built b;
    QMap<QString, QString> data;
    QStringList remotes;
    QString proto = "udp", port = "1194";
    QString block;
    QString blockText;
    QDir().mkpath(blobDir(uuid));
    auto blob = [&](const QString &name, const QString &content) {
        const QString path = blobDir(uuid) + "/" + name + ".pem";
        writePrivate(path, content.toUtf8());
        return path;
    };
    QString keyDirection;
    static const QStringList ignorable = {"client", "nobind", "persist-key", "persist-tun", "resolv-retry", "verb",
                                          "mute", "mute-replay-warnings", "redirect-gateway", "pull", "tls-client",
                                          "auth-nocache", "rcvbuf", "sndbuf", "setenv", "explicit-exit-notify"};
    for (const QString &raw : text.split('\n')) {
        const QString line = raw.trimmed();
        if (!block.isEmpty()) {
            if (line == "</" + block + ">") {
                if (block == u"ca" || block == u"cert" || block == u"key" || block == u"tls-crypt" || block == u"tls-crypt-v2") {
                    data[block] = blob(block, blockText);
                } else if (block == u"tls-auth") {
                    data["ta"] = blob("ta", blockText);
                }
                block.clear();
                blockText.clear();
            } else {
                blockText += line + '\n';
            }
            continue;
        }
        if (line.startsWith('<') && line.endsWith('>')) {
            block = line.mid(1, line.size() - 2);
            continue;
        }
        if (line.isEmpty() || line.startsWith('#') || line.startsWith(';')) {
            continue;
        }
        const QStringList w = line.split(QRegularExpression("\\s+"));
        const QString d = w[0].toLower();
        const QString v = w.value(1);
        if (d == u"remote") {
            remotes << QStringList{v, w.value(2), w.value(3)}.join('\x1f');
        } else if (d == u"proto") {
            proto = v.startsWith(u"tcp") ? "tcp" : "udp";
        } else if (d == u"port") {
            port = v;
        } else if (d == u"dev") {
            data["dev-type"] = v.startsWith(u"tap") ? "tap" : "tun";
        } else if (d == u"cipher" || d == u"data-ciphers" || d == u"auth" || d == u"tls-cipher"
                   || d == u"tls-version-min" || d == u"tls-version-max" || d == u"remote-cert-tls"
                   || d == u"ping" || d == u"ping-exit" || d == u"ping-restart" || d == u"mssfix" || d == u"compress") {
            data[d] = v;
        } else if (d == u"keepalive") {
            data["ping"] = v;
            data["ping-restart"] = w.value(2);
        } else if (d == u"float") {
            data["float"] = "yes";
        } else if (d == u"comp-lzo") {
            data["comp-lzo"] = v.isEmpty() ? "adaptive" : v;
        } else if (d == u"tun-mtu") {
            data["tunnel-mtu"] = v;
        } else if (d == u"reneg-sec") {
            data["reneg-seconds"] = v;
        } else if (d == u"key-direction") {
            keyDirection = v;
        } else if (d == u"verify-x509-name") {
            data["verify-x509-name"] = (w.value(2).isEmpty() ? QStringLiteral("subject") : w.value(2)) + ":" + v;
        } else if (d == u"auth-user-pass") {
            b.error = QStringLiteral("This configuration needs a user name and password, which apps cannot pass to the phone yet.");
            return b;
        } else if (d == u"ca" || d == u"cert" || d == u"key" || d == u"tls-auth") {
            b.error = QStringLiteral("This configuration points to files elsewhere; use one with the certificates inside it.");
            return b;
        } else if (!ignorable.contains(d)) {
            b.ignored << d;
        }
    }
    if (data.contains("ta") && !keyDirection.isEmpty()) {
        data["ta-dir"] = keyDirection;
    }
    if (!data.contains("ca") || remotes.isEmpty()) {
        b.error = QStringLiteral("This OpenVPN configuration has no server or no certificate authority.");
        return b;
    }
    if (!data.contains("cert") || !data.contains("key")) {
        b.error = QStringLiteral("This OpenVPN configuration has no client certificate.");
        return b;
    }
    data["connection-type"] = "tls";
    QStringList list;
    for (const QString &r : std::as_const(remotes)) {
        const QStringList p = r.split('\x1f');
        const QString pr = p.value(2).isEmpty() ? proto : (p.value(2).startsWith(u"tcp") ? "tcp" : "udp");
        const QString host = p.value(0);
        list << host + ":" + (p.value(1).isEmpty() ? port : p.value(1)) + ":" + pr;
        b.endpoints << host + ":" + (p.value(1).isEmpty() ? port : p.value(1));
    }
    data["remote"] = list.join(", ");
    QVariantMap vpn{{"service-type", "org.freedesktop.NetworkManager.openvpn"}};
    vpn["data"] = QVariant::fromValue(data);
    b.settings["connection"] = {{"type", "vpn"}};
    b.settings["vpn"] = vpn;
    b.settings["ipv4"] = {{"method", "auto"}};
    b.settings["ipv6"] = {{"method", "auto"}};
    return b;
}

}

VpnService::VpnService(const QString &appId, QObject *parent) : QObject(parent), m_appId(appId)
{
    qDBusRegisterMetaType<NMSettings>();
    qDBusRegisterMetaType<QList<QVariantMap>>();
    qDBusRegisterMetaType<QMap<QString, QString>>();
}

VpnService::~VpnService()
{
    if (m_monitor) {
        m_monitor->kill();
        m_monitor->waitForFinished(500);
    }
}

QStringList VpnService::owned() const
{
    QFile f(ownersFile());
    const QJsonObject all = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    QStringList out;
    for (const QJsonValue &v : all.value(m_appId).toArray()) {
        out << v.toString();
    }
    return out;
}

void VpnService::setOwned(const QStringList &uuids) const
{
    QFile f(ownersFile());
    QJsonObject all = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    f.close();
    all[m_appId] = QJsonArray::fromStringList(uuids);
    QDir().mkpath(QFileInfo(ownersFile()).absolutePath());
    writePrivate(ownersFile(), QJsonDocument(all).toJson());
}

QJsonObject VpnService::status() const
{
    const QStringList mine = owned();
    QJsonArray profiles;
    const Run all = nmcli({"-t", "-f", "NAME,UUID,TYPE", "connection", "show"});
    QStringList present;
    for (const QString &line : all.out.split('\n', Qt::SkipEmptyParts)) {
        const QStringList f = terse(line);
        if (mine.contains(f.value(1))) {
            present << f.value(1);
            profiles.append(QJsonObject{{"uuid", f.value(1)}, {"name", f.value(0)},
                                        {"kind", f.value(2) == u"wireguard" ? "wireguard" : "openvpn"}});
        }
    }
    QJsonObject active{{"state", "off"}};
    const Run act = nmcli({"-t", "-f", "UUID,STATE,DEVICE", "connection", "show", "--active"});
    for (const QString &line : act.out.split('\n', Qt::SkipEmptyParts)) {
        const QStringList f = terse(line);
        if (present.contains(f.value(0))) {
            active = {{"uuid", f.value(0)}, {"state", f.value(1)}, {"device", f.value(2)}};
            break;
        }
    }
    QSettings conf(alwaysOnFile(), QSettings::IniFormat);
    QString always = conf.value("always-on/uuid").toString();
    if (!present.contains(always)) {
        always.clear();
    }
    return {{"ok", true}, {"profiles", profiles}, {"active", active}, {"alwaysOn", always},
            {"lockdown", !always.isEmpty() && conf.value("always-on/lockdown").toBool()}};
}

void VpnService::handle(const QJsonObject &req, QLocalSocket *socket, const Reply &reply)
{
    const QString action = req.value("action").toString();
    const QString uuid = req.value("uuid").toString();
    auto fail = [&reply](const QString &message) { reply({{"ok", false}, {"error", "failed"}, {"message", message}}); };
    if (action == u"list" || action == u"prepare") {
        reply(status());
    } else if (action == u"import") {
        importConfig(req, reply);
    } else if (action == u"connect" || action == u"disconnect") {
        if (!owns(uuid)) {
            fail(QStringLiteral("That VPN does not belong to this app."));
            return;
        }
        // Several of the app's VPNs never run at once.
        if (action == u"connect") {
            for (const QString &other : owned()) {
                if (other != uuid) {
                    nmcli({"connection", "down", other}, 3000);
                }
            }
        }
        auto *p = new QProcess(this);
        connect(p, &QProcess::finished, this, [this, p, reply, action](int code) {
            p->deleteLater();
            if (code != 0) {
                const QString err = QString::fromUtf8(p->readAllStandardError()).trimmed();
                reply({{"ok", false}, {"error", "failed"},
                       {"message", action == u"connect" ? QStringLiteral("The VPN could not connect. %1").arg(err.section('\n', 0, 0))
                                                        : QStringLiteral("The VPN did not disconnect.")}});
                return;
            }
            reply(status());
        });
        // Waits for the tunnel; the app sees progress through watch meanwhile.
        p->start("nmcli", {"--wait", "60", "connection", action == u"connect" ? "up" : "down", uuid});
    } else if (action == u"remove") {
        if (!owns(uuid)) {
            fail(QStringLiteral("That VPN does not belong to this app."));
            return;
        }
        nmcli({"connection", "delete", uuid});
        QDir(blobDir(uuid)).removeRecursively();
        QStringList mine = owned();
        mine.removeAll(uuid);
        setOwned(mine);
        reply(status());
        pokeLockdown();
    } else if (action == u"always-on") {
        alwaysOn(req, reply);
    } else if (action == u"watch") {
        m_watchers << QPointer<QLocalSocket>(socket);
        startMonitor();
        reply(status());
    } else {
        reply({{"ok", false}, {"error", "unknown-request"}});
    }
}

void VpnService::importConfig(const QJsonObject &req, const Reply &reply)
{
    const QString kind = req.value("kind").toString();
    const QString text = req.value("config").toString();
    QString name = req.value("name").toString().simplified().left(60);
    if (name.isEmpty()) {
        name = QStringLiteral("VPN");
    }
    if (text.size() > 256 * 1024 || (kind != u"wireguard" && kind != u"openvpn")) {
        reply({{"ok", false}, {"error", "failed"}, {"message", "This is not a configuration the phone can use."}});
        return;
    }
    const QString uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString ifname = req.value("interface").toString();
    static const QRegularExpression ifre("^[a-z0-9_-]{1,15}$");
    if (!ifre.match(ifname).hasMatch()) {
        ifname = "wg-" + uuid.left(8);
    }
    Built b = kind == u"wireguard" ? wireguard(text, ifname) : openvpn(text, uuid);
    if (!b.error.isEmpty()) {
        QDir(blobDir(uuid)).removeRecursively();
        reply({{"ok", false}, {"error", "failed"}, {"message", b.error}});
        return;
    }
    // Only the person may see, use or change it; it never starts by itself
    // (always-on is the lockdown script's job, which knows the network).
    b.settings["connection"]["id"] = name;
    b.settings["connection"]["uuid"] = uuid;
    b.settings["connection"]["autoconnect"] = false;
    b.settings["connection"]["permissions"] = QStringList{"user:" + user() + ":"};
    QDBusMessage add = QDBusMessage::createMethodCall(NM, "/org/freedesktop/NetworkManager/Settings",
                                                      "org.freedesktop.NetworkManager.Settings", "AddConnection");
    add << QVariant::fromValue(b.settings);
    const QDBusMessage r = QDBusConnection::systemBus().call(add, QDBus::Block, 10000);
    if (r.type() == QDBusMessage::ErrorMessage) {
        QDir(blobDir(uuid)).removeRecursively();
        reply({{"ok", false}, {"error", "failed"}, {"message", "The phone did not accept it: " + r.errorMessage()}});
        return;
    }
    QStringList mine = owned();
    mine << uuid;
    const QString replace = req.value("replace").toString();
    if (!replace.isEmpty() && mine.contains(replace)) {
        // Carry always-on over to the replacement, then remove the old one.
        QSettings conf(alwaysOnFile(), QSettings::IniFormat);
        if (conf.value("always-on/uuid").toString() == replace) {
            conf.setValue("always-on/uuid", uuid);
            conf.sync();
        }
        const bool wasActive = nmcli({"-t", "-f", "UUID", "connection", "show", "--active"}).out.contains(replace);
        nmcli({"connection", "delete", replace});
        QDir(blobDir(replace)).removeRecursively();
        mine.removeAll(replace);
        if (wasActive) {
            QProcess::startDetached("nmcli", {"connection", "up", uuid});
        }
    }
    setOwned(mine);
    QJsonObject out = status();
    out["uuid"] = uuid;
    out["ignored"] = QJsonArray::fromStringList(b.ignored);
    out["endpoints"] = QJsonArray::fromStringList(b.endpoints);
    reply(out);
    pokeLockdown();
}

void VpnService::alwaysOn(const QJsonObject &req, const Reply &reply)
{
    const QString uuid = req.value("uuid").toString();
    if (!uuid.isEmpty() && !owns(uuid)) {
        reply({{"ok", false}, {"error", "failed"}, {"message", "That VPN does not belong to this app."}});
        return;
    }
    QDir().mkpath(QFileInfo(alwaysOnFile()).absolutePath());
    QSettings conf(alwaysOnFile(), QSettings::IniFormat);
    if (uuid.isEmpty()) {
        conf.remove("always-on");
    } else {
        conf.setValue("always-on/uuid", uuid);
        conf.setValue("always-on/lockdown", req.value("lockdown").toBool());
        conf.setValue("always-on/app", m_appId);
    }
    conf.sync();
    pokeLockdown();
    if (!uuid.isEmpty()) {
        QProcess::startDetached("nmcli", {"connection", "up", uuid});
    }
    reply(status());
}

// One "nmcli monitor" for the app's lifetime: it prints a line on every
// change, and each change sends the app a fresh status. Nothing polls.
void VpnService::startMonitor()
{
    if (m_monitor) {
        return;
    }
    m_monitor = new QProcess(this);
    connect(m_monitor, &QProcess::readyReadStandardOutput, this, [this] {
        m_monitor->readAllStandardOutput();
        const QByteArray line = QJsonDocument(status()).toJson(QJsonDocument::Compact) + '\n';
        for (const QPointer<QLocalSocket> &s : std::as_const(m_watchers)) {
            if (s) {
                s->write(line);
            }
        }
    });
    m_monitor->start("nmcli", {"monitor"});
}
