// SPDX-License-Identifier: GPL-3.0-or-later
#include "vpn.h"

#include "broker.h"
#include "configs.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QSaveFile>
#include <QSettings>
#include <QSslCertificate>
#include <QStandardPaths>
#include <QTimeZone>

namespace
{

QSettings &settings()
{
    static QSettings s(QDir::home().filePath(".config/vpn.conf"), QSettings::IniFormat);
    return s;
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

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// Renew the anonymous certificate this long before it runs out, while the
// tunnel (or the plain network) can still reach the provider: with the
// kill switch on and the tunnel down, nothing but the gateways is reachable.
constexpr qint64 kRenewDays = 7;

}

Vpn::Vpn(QObject *parent) : QObject(parent)
{
    QDir().mkpath(riseupDir());
    if (const QByteArray s = readAll(riseupDir() + "/eip-service.json"); !s.isEmpty()) {
        m_service = leap::parseService(s, nullptr);
    }
    m_recommended = settings().value("riseup/recommended").toStringList();
    connect(&m_watch, &QLocalSocket::readyRead, this, [this] {
        m_buffer += m_watch.readAll();
        int nl;
        // Only the newest status matters; a frozen app may come back to several.
        QJsonObject last;
        while ((nl = m_buffer.indexOf('\n')) >= 0) {
            last = QJsonDocument::fromJson(m_buffer.left(nl)).object();
            m_buffer.remove(0, nl + 1);
        }
        if (!last.isEmpty()) {
            apply(last);
        }
    });
    probe();
}

QString Vpn::riseupDir() const
{
    return QDir::home().filePath("riseup");
}

bool Vpn::downloadsAvailable() const
{
    return QFileInfo(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).isDir();
}

void Vpn::setError(const QString &e)
{
    m_error = e;
    emit changed();
}

void Vpn::setBusy(bool b)
{
    m_busy = b;
    emit changed();
}

void Vpn::request(QJsonObject req, const std::function<void(const QJsonObject &)> &done)
{
    req["op"] = "vpn";
    broker::call(this, req, done);
}

void Vpn::probe()
{
    if (!broker::available()) {
        m_checking = false;
        emit changed();
        return;
    }
    request({{"action", "list"}}, [this](const QJsonObject &r) {
        m_checking = false;
        m_supported = r.value("error").toString() != u"unknown-request" && r.value("error").toString() != u"unavailable";
        if (r.value("ok").toBool()) {
            m_granted = true;
            apply(r);
            watch();
        } else if (r.value("error").toString() == u"not-prepared") {
            m_granted = false;
        }
        emit changed();
    });
}

void Vpn::watch()
{
    if (m_watch.state() != QLocalSocket::UnconnectedState) {
        return;
    }
    m_watch.connectToServer(qEnvironmentVariable("WILD_BROKER"));
    if (m_watch.waitForConnected(2000)) {
        m_watch.write(QJsonDocument(QJsonObject{{"op", "vpn"}, {"action", "watch"}}).toJson(QJsonDocument::Compact) + '\n');
    }
}

void Vpn::apply(const QJsonObject &s)
{
    if (s.contains("profiles")) {
        m_profiles = s.value("profiles").toArray().toVariantList();
    }
    const QJsonObject active = s.value("active").toObject();
    m_activeUuid = active.value("uuid").toString();
    const QString st = active.value("state").toString();
    m_state = st == u"activated" ? QStringLiteral("on")
            : st == u"activating" ? QStringLiteral("connecting")
            : st == u"deactivating" ? QStringLiteral("disconnecting")
                                    : QStringLiteral("off");
    m_alwaysOnUuid = s.value("alwaysOn").toString();
    m_lockdown = s.value("lockdown").toBool();
    // A Riseup profile someone removed outside the app is forgotten here too.
    const QString riseup = settings().value("riseup/uuid").toString();
    if (!riseup.isEmpty() && s.contains("profiles")) {
        bool found = false;
        for (const QVariant &p : std::as_const(m_profiles)) {
            found = found || p.toMap().value("uuid").toString() == riseup;
        }
        if (!found) {
            settings().remove("riseup/uuid");
        }
    }
    emit changed();
}

void Vpn::withPermission(const std::function<void()> &then)
{
    if (m_granted) {
        then();
        return;
    }
    request({{"action", "prepare"}, {"reason", tr("It asked because you tapped Connect.")}}, [this, then](const QJsonObject &r) {
        if (!r.value("ok").toBool()) {
            setBusy(false);
            setError(r.value("error").toString() == u"denied"
                         ? tr("VPN is not allowed to set up a VPN. You can change that in Settings, Apps.")
                         : tr("This phone could not set up the VPN."));
            return;
        }
        m_granted = true;
        watch();
        then();
    });
}

QString Vpn::selected() const
{
    const QString s = settings().value("selected").toString();
    for (const QVariant &p : m_profiles) {
        if (p.toMap().value("uuid").toString() == s) {
            return s;
        }
    }
    return m_profiles.isEmpty() ? QString() : m_profiles.first().toMap().value("uuid").toString();
}

void Vpn::setSelected(const QString &uuid)
{
    const bool reconnect = (m_state == u"on" || m_state == u"connecting") && uuid != m_activeUuid;
    settings().setValue("selected", uuid);
    emit changed();
    if (reconnect) {
        connectUuid(uuid);
    }
    if (alwaysOn()) {
        setAlwaysOn(true, m_lockdown);
    }
}

QString Vpn::riseupUuid() const
{
    return settings().value("riseup/uuid").toString();
}

QVariantList Vpn::locations() const
{
    QVariantList out;
    if (!m_service) {
        return out;
    }
    for (const leap::Location &l : m_service->locations) {
        int n = 0;
        for (const leap::Gateway &g : m_service->gateways) {
            n += g.location == l.key ? 1 : 0;
        }
        if (n > 0) {
            out << QVariantMap{{"key", l.key}, {"name", l.name}, {"country", l.countryCode}, {"gateways", n}};
        }
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("name").toString() < b.toMap().value("name").toString();
    });
    return out;
}

QString Vpn::location() const
{
    return settings().value("riseup/location", "auto").toString();
}

QString Vpn::locationName() const
{
    const QString key = location();
    if (m_service) {
        for (const leap::Location &l : m_service->locations) {
            if (l.key == key) {
                return l.name;
            }
        }
    }
    return tr("Fastest");
}

QString Vpn::certExpires() const
{
    const QList<QSslCertificate> c = QSslCertificate::fromData(readAll(riseupDir() + "/cert.pem"));
    return c.isEmpty() ? QString() : QLocale().toString(c.first().expiryDate().toLocalTime().date(), QLocale::LongFormat);
}

void Vpn::toggle()
{
    setError({});
    if (m_state == u"on" || m_state == u"connecting") {
        setBusy(true);
        request({{"action", "disconnect"}, {"uuid", m_activeUuid}}, [this](const QJsonObject &r) {
            setBusy(false);
            if (!r.value("ok").toBool()) {
                setError(r.value("message").toString(tr("The VPN did not disconnect.")));
            }
        });
        return;
    }
    const QString uuid = selected();
    if (uuid.isEmpty()) {
        addRiseup();
        return;
    }
    connectUuid(uuid);
}

void Vpn::connectUuid(const QString &uuid)
{
    setBusy(true);
    withPermission([this, uuid] {
        auto go = [this](const QString &id) {
            if (id.isEmpty()) {
                setBusy(false);
                return;
            }
            request({{"action", "connect"}, {"uuid", id}}, [this](const QJsonObject &r) {
                setBusy(false);
                if (!r.value("ok").toBool()) {
                    setError(r.value("message").toString(tr("The VPN could not connect.")));
                }
            });
        };
        if (uuid == riseupUuid()) {
            prepareRiseup(go);
        } else {
            go(uuid);
        }
    });
}

void Vpn::addRiseup()
{
    setError({});
    setBusy(true);
    withPermission([this] {
        prepareRiseup([this](const QString &uuid) {
            if (uuid.isEmpty()) {
                setBusy(false);
                return;
            }
            settings().setValue("selected", uuid);
            emit imported(uuid, QStringLiteral("Riseup"));
            connectUuid(uuid);
        });
    });
}

void Vpn::prepareRiseup(const std::function<void(QString)> &then)
{
    const QList<QSslCertificate> cert = QSslCertificate::fromData(readAll(riseupDir() + "/cert.pem"));
    const bool fresh = !cert.isEmpty() && cert.first().expiryDate() > QDateTime::currentDateTimeUtc().addDays(kRenewDays);
    if (fresh && m_service && !riseupUuid().isEmpty()) {
        then(riseupUuid());
        return;
    }
    if (!m_riseup) {
        m_riseup = new leap::Client(leap::knownProviders().first(), &m_net, this);
    }
    auto fail = std::make_shared<QMetaObject::Connection>();
    auto ok = std::make_shared<QMetaObject::Connection>();
    auto certOk = std::make_shared<QMetaObject::Connection>();
    auto cleanup = [fail, ok, certOk] {
        QObject::disconnect(*fail);
        QObject::disconnect(*ok);
        QObject::disconnect(*certOk);
    };
    *fail = connect(m_riseup, &leap::Client::failed, this, [this, then, cleanup](const QString &why) {
        cleanup();
        // An old certificate still works until it runs out.
        if (!riseupUuid().isEmpty() && !certExpires().isEmpty()) {
            then(riseupUuid());
            return;
        }
        setError(why);
        then(QString());
    });
    *ok = connect(m_riseup, &leap::Client::serviceReady, this,
                  [this](const leap::Service &s, const QStringList &recommended) {
        m_service = s;
        writePrivate(riseupDir() + "/eip-service.json", s.raw);
        m_recommended = recommended;
        settings().setValue("riseup/recommended", recommended);
        emit changed();
        m_riseup->fetchCertificate();
    });
    *certOk = connect(m_riseup, &leap::Client::certificateReady, this,
                      [this, then, cleanup](const QByteArray &certPem, const QByteArray &keyPem, const QDateTime &) {
        cleanup();
        writePrivate(riseupDir() + "/cert.pem", certPem);
        writePrivate(riseupDir() + "/key.pem", keyPem);
        importRiseup(then);
    });
    // The service list is fetched again with the certificate, so places
    // and gateways the provider changed are picked up at the same time.
    m_riseup->fetchService();
}

void Vpn::importRiseup(const std::function<void(QString)> &then)
{
    if (!m_service) {
        then(QString());
        return;
    }
    QList<leap::Gateway> gateways;
    const QString loc = location();
    if (loc == u"auto") {
        // menshen's order when it answered, else Bitmask's time zone order.
        for (const QString &h : std::as_const(m_recommended)) {
            for (const leap::Gateway &g : m_service->gateways) {
                if (g.host == h) {
                    gateways << g;
                }
            }
        }
        if (gateways.isEmpty()) {
            const int tz = QDateTime::currentDateTime().offsetFromUtc() / 3600;
            gateways = leap::byTimezone(m_service->gateways, m_service->locations, tz);
        }
    } else {
        for (const leap::Gateway &g : m_service->gateways) {
            if (g.location == loc) {
                gateways << g;
            }
        }
    }
    gateways = gateways.mid(0, 3);
    const QString config = leap::openvpnConfig(*m_service, gateways, m_riseup ? m_riseup->caPem() : QByteArray(),
                                               readAll(riseupDir() + "/cert.pem"), readAll(riseupDir() + "/key.pem"));
    QJsonObject req{{"action", "import"}, {"kind", "openvpn"}, {"name", QStringLiteral("Riseup")}, {"config", config}};
    if (!riseupUuid().isEmpty()) {
        req["replace"] = riseupUuid();
    }
    request(req, [this, then](const QJsonObject &r) {
        if (!r.value("ok").toBool()) {
            setError(r.value("message").toString(tr("Riseup's settings could not be saved.")));
            then(QString());
            return;
        }
        settings().setValue("riseup/uuid", r.value("uuid").toString());
        apply(r);
        then(r.value("uuid").toString());
    });
}

void Vpn::setLocation(const QString &key)
{
    settings().setValue("riseup/location", key);
    emit changed();
    if (riseupUuid().isEmpty()) {
        return;
    }
    const bool wasOn = m_activeUuid == riseupUuid() && (m_state == u"on" || m_state == u"connecting");
    if (!m_riseup) {
        m_riseup = new leap::Client(leap::knownProviders().first(), &m_net, this);
    }
    setBusy(true);
    importRiseup([this, wasOn](const QString &uuid) {
        setBusy(false);
        settings().setValue("selected", uuid);
        if (wasOn && !uuid.isEmpty()) {
            connectUuid(uuid);
        }
        if (alwaysOn()) {
            setAlwaysOn(true, m_lockdown);
        }
    });
}

QVariantList Vpn::configFiles() const
{
    QVariantList out;
    const QDir dir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    for (const QFileInfo &fi : dir.entryInfoList({"*.conf", "*.ovpn"}, QDir::Files, QDir::Time)) {
        if (fi.size() > 256 * 1024) {
            continue;
        }
        const configs::Parsed p = configs::parse(QString::fromUtf8(readAll(fi.absoluteFilePath())), fi.fileName());
        if (p.kind.isEmpty()) {
            continue;
        }
        out << QVariantMap{{"path", fi.absoluteFilePath()}, {"name", fi.fileName()},
                           {"kind", p.kind == u"wireguard" ? QStringLiteral("WireGuard") : QStringLiteral("OpenVPN")},
                           {"server", p.endpoints.isEmpty() ? QString() : p.endpoints.first().host}};
    }
    return out;
}

QString Vpn::readFile(const QString &path) const
{
    const QString downloads = QFileInfo(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).canonicalFilePath();
    if (!QFileInfo(path).canonicalFilePath().startsWith(downloads + '/')) {
        return {};
    }
    return QString::fromUtf8(readAll(path));
}

QVariantMap Vpn::inspect(const QString &text, const QString &fileName) const
{
    const configs::Parsed p = configs::parse(text, fileName);
    QStringList servers;
    for (const configs::Endpoint &e : p.endpoints) {
        servers << e.host;
    }
    servers.removeDuplicates();
    return {{"kind", p.kind}, {"name", p.suggestedName}, {"servers", servers}, {"warnings", p.warnings},
            {"error", p.needsPassword ? tr("This OpenVPN file asks for a user name and password. Wild OS VPN cannot ask for them yet; use your provider's WireGuard file instead.") : p.error}};
}

void Vpn::importConfig(const QString &text, const QString &name)
{
    const configs::Parsed p = configs::parse(text);
    if (!p.error.isEmpty() || p.needsPassword) {
        setError(inspect(text, QString()).value("error").toString());
        return;
    }
    setError({});
    setBusy(true);
    // Server names become addresses now, so the kill switch can allow exactly
    // them without letting name lookups out while the tunnel is down.
    auto resolved = std::make_shared<QHash<QString, QString>>();
    auto pending = std::make_shared<QStringList>();
    for (const configs::Endpoint &e : p.endpoints) {
        if (!e.host.contains(':') && !e.host.front().isDigit() && !pending->contains(e.host)) {
            *pending << e.host;
        }
    }
    auto finish = [this, text, name, kind = p.kind, resolved] {
        const QString pinned = configs::pinAddresses(text, kind, *resolved);
        withPermission([this, pinned, name, kind] {
            const QString n = name.trimmed().isEmpty() ? tr("My VPN") : name.trimmed();
            QJsonObject req{{"action", "import"}, {"kind", kind}, {"name", n}, {"config", pinned}};
            if (kind == u"wireguard") {
                req["interface"] = configs::interfaceName(n);
            }
            request(req, [this, n](const QJsonObject &r) {
                setBusy(false);
                if (!r.value("ok").toBool()) {
                    setError(r.value("message").toString(tr("The configuration could not be added.")));
                    return;
                }
                apply(r);
                settings().setValue("selected", r.value("uuid").toString());
                emit imported(r.value("uuid").toString(), n);
                emit changed();
            });
        });
    };
    if (pending->isEmpty()) {
        finish();
        return;
    }
    auto left = std::make_shared<int>(int(pending->size()));
    for (const QString &host : std::as_const(*pending)) {
        QHostInfo::lookupHost(host, this, [this, host, resolved, left, finish](const QHostInfo &info) {
            for (const QHostAddress &a : info.addresses()) {
                if (a.protocol() == QAbstractSocket::IPv4Protocol) {
                    resolved->insert(host, a.toString());
                    break;
                }
            }
            if (--*left == 0) {
                if (resolved->isEmpty()) {
                    setBusy(false);
                    setError(tr("The server's name could not be looked up. Check the internet connection."));
                    return;
                }
                finish();
            }
        });
    }
}

void Vpn::remove(const QString &uuid)
{
    setBusy(true);
    request({{"action", "remove"}, {"uuid", uuid}}, [this, uuid](const QJsonObject &r) {
        setBusy(false);
        if (uuid == riseupUuid()) {
            settings().remove("riseup/uuid");
        }
        apply(r);
    });
}

void Vpn::setAlwaysOn(bool on, bool lockdown)
{
    setBusy(true);
    withPermission([this, on, lockdown] {
        const QString uuid = on ? selected() : QString();
        request({{"action", "always-on"}, {"uuid", uuid}, {"lockdown", on && lockdown}}, [this](const QJsonObject &r) {
            setBusy(false);
            if (!r.value("ok").toBool()) {
                setError(r.value("message").toString(tr("That could not be changed.")));
                return;
            }
            apply(r);
        });
    });
}

void Vpn::openDonate()
{
    QDesktopServices::openUrl(QUrl(leap::knownProviders().first().donateUrl));
}
