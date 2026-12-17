// SPDX-License-Identifier: GPL-3.0-or-later
// Ported from Bitmask (LEAP, GPL-3.0-or-later): pkg/vpn/bonafide
// (eip_service.go, gateways.go, auth_anon.go) and pkg/vpn/openvpn.go.
#include "leap.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSslConfiguration>
#include <QSslKey>
#include <QTimeZone>

namespace leap
{

QList<Provider> knownProviders()
{
    return {Provider{"riseup", "Riseup", "https://api.black.riseup.net/", "https://api.black.riseup.net:9001/json",
                     ":/qt/qml/WildVpn/data/riseup-ca.crt",
                     "825fe0695d0134e7b7c80dd624cf33780d8e5e7fbd782ca0c8a87e24e108b468",
                     "https://riseup.net/provider.json", "https://riseup.net/vpn/donate",
                     "https://riseup.net/vpn"}};
}

std::optional<Service> parseService(const QByteArray &json, QString *error)
{
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    if (root.value("version").toInt() != 3 || !root.value("gateways").isArray()) {
        if (error) {
            *error = QStringLiteral("The provider sent a gateway list this app cannot read.");
        }
        return std::nullopt;
    }
    Service s;
    s.raw = json;
    s.openvpn = root.value("openvpn_configuration").toObject();
    const QJsonObject locs = root.value("locations").toObject();
    for (auto it = locs.begin(); it != locs.end(); ++it) {
        const QJsonObject l = it.value().toObject();
        s.locations << Location{it.key(), l.value("name").toString(it.key()), l.value("country_code").toString(),
                                l.value("timezone").toString().toInt()};
    }
    for (const QJsonValue &v : root.value("gateways").toArray()) {
        const QJsonObject g = v.toObject();
        Gateway gw{g.value("host").toString(), g.value("ip_address").toString(), g.value("location").toString(), {}, {}};
        for (const QJsonValue &t : g.value("capabilities").toObject().value("transport").toArray()) {
            const QJsonObject tr = t.toObject();
            if (tr.value("type").toString() != u"openvpn") {
                continue; // obfs4 and kcp need Bitmask's obfsvpn, which NetworkManager cannot run
            }
            for (const QJsonValue &p : tr.value("ports").toArray()) {
                gw.ports << p.toString();
            }
            for (const QJsonValue &p : tr.value("protocols").toArray()) {
                gw.protocols << p.toString();
            }
        }
        // Only a literal IPv4 address: the kill switch lets traffic through
        // to the gateways by address, before any name can be looked up.
        static const QRegularExpression ipv4(QStringLiteral("^\\d{1,3}(\\.\\d{1,3}){3}$"));
        if (!gw.ports.isEmpty() && ipv4.match(gw.ip).hasMatch()) {
            s.gateways << gw;
        }
    }
    if (s.gateways.isEmpty()) {
        if (error) {
            *error = QStringLiteral("The provider listed no gateways this phone can use.");
        }
        return std::nullopt;
    }
    return s;
}

QList<Gateway> byTimezone(const QList<Gateway> &all, const QList<Location> &locations, int offsetHours)
{
    auto distance = [offsetHours, &locations](const Gateway &g) {
        int tz = 0;
        for (const Location &l : locations) {
            if (l.key == g.location) {
                tz = l.timezone;
            }
        }
        int d = std::abs(offsetHours - tz);
        return d > 12 ? 24 - d : d;
    };
    QList<Gateway> out = all;
    std::stable_sort(out.begin(), out.end(), [&distance](const Gateway &a, const Gateway &b) {
        return distance(a) < distance(b);
    });
    return out;
}

QString openvpnConfig(const Service &service, const QList<Gateway> &gateways, const QByteArray &caPem,
                      const QByteArray &certPem, const QByteArray &keyPem, bool udp)
{
    // connect-timeout: a gateway that does not answer is left after 5 s,
    // not OpenVPN's 20. Two silent ones in a row kept the phone on
    // Connecting for 40 s, and it looked as if Riseup did not work
    // (2026-11-27).
    QStringList lines{"client", "dev tun", "remote-cert-tls server", "nobind", "persist-key", "connect-timeout 5"};
    // The provider's options, as Bitmask passes them; only the ones that
    // shape the tunnel, never anything that would run a program.
    static const QStringList allowed = {"auth", "cipher", "data-ciphers", "keepalive", "tls-cipher",
                                        "tls-version-min", "float", "rcvbuf", "sndbuf", "verb"};
    for (auto it = service.openvpn.begin(); it != service.openvpn.end(); ++it) {
        if (!allowed.contains(it.key())) {
            continue;
        }
        const QString value = it.value().toString().simplified();
        static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9 :._-]*$"));
        if (!safe.match(value).hasMatch()) {
            continue;
        }
        lines << (value.isEmpty() ? it.key() : it.key() + ' ' + value);
    }
    // NetworkManager's importer keeps the first remote's protocol for all.
    const QString proto = udp ? QStringLiteral("udp") : QStringLiteral("tcp");
    for (const Gateway &g : gateways) {
        if (!g.protocols.contains(proto)) {
            continue;
        }
        for (const QString &port : g.ports) {
            if (port != u"53") {
                lines << QStringLiteral("remote %1 %2 %3").arg(g.ip, port, proto);
                break;
            }
        }
    }
    lines << "<ca>" << QString::fromLatin1(caPem.trimmed()) << "</ca>";
    lines << "<cert>" << QString::fromLatin1(certPem.trimmed()) << "</cert>";
    lines << "<key>" << QString::fromLatin1(keyPem.trimmed()) << "</key>";
    return lines.join('\n') + '\n';
}

Client::Client(const Provider &provider, QNetworkAccessManager *net, QObject *parent)
    : QObject(parent), m_provider(provider), m_net(net)
{
    QFile f(provider.caFile);
    if (f.open(QIODevice::ReadOnly)) {
        m_ca = f.readAll();
    }
    m_roots = QSslConfiguration::defaultConfiguration().caCertificates();
    m_roots << QSslCertificate::fromData(m_ca);
}

bool Client::checkCa()
{
    const QList<QSslCertificate> ca = QSslCertificate::fromData(m_ca);
    return !ca.isEmpty()
        && ca.first().digest(QCryptographicHash::Sha256).toHex() == m_provider.caSha256.toLatin1()
        && ca.first().expiryDate() > QDateTime::currentDateTimeUtc();
}

QNetworkReply *Client::get(const QString &path, bool post)
{
    QNetworkRequest req(QUrl(path.startsWith(u"https://") ? path : m_provider.apiUrl + path));
    // The phone's roots plus the provider's own, as Bitmask's bonafide.New().
    QSslConfiguration tls = QSslConfiguration::defaultConfiguration();
    tls.setCaCertificates(m_roots);
    req.setSslConfiguration(tls);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    req.setHeader(QNetworkRequest::UserAgentHeader, "Wild OS VPN");
    req.setTransferTimeout(20000);
    return post ? m_net->post(req, QByteArray()) : m_net->get(req);
}

void Client::fetchService()
{
    if (!checkCa()) {
        emit failed(tr("This app's copy of %1's certificate authority has expired. Update the app.").arg(m_provider.name));
        return;
    }
    QNetworkReply *r = get("3/config/eip-service.json");
    connect(r, &QNetworkReply::finished, this, [this, r] {
        r->deleteLater();
        if (r->error() != QNetworkReply::NoError) {
            emit failed(tr("%1 could not be reached: %2").arg(m_provider.name, r->errorString()));
            return;
        }
        QString why;
        const auto service = parseService(r->readAll(), &why);
        if (!service) {
            emit failed(why);
            return;
        }
        // menshen's ordering knows the phone's rough place from its address;
        // if it does not answer, fall back on time zones as Bitmask does.
        QNetworkReply *g = get(m_provider.geoUrl);
        const Service s = *service;
        connect(g, &QNetworkReply::finished, this, [this, g, s] {
            g->deleteLater();
            QStringList hosts;
            if (g->error() == QNetworkReply::NoError) {
                for (const QJsonValue &v : QJsonDocument::fromJson(g->readAll()).object().value("gateways").toArray()) {
                    hosts << v.toString();
                }
            }
            emit serviceReady(s, hosts);
        });
    });
}

void Client::fetchCertificate()
{
    QNetworkReply *r = get("3/cert", true);
    connect(r, &QNetworkReply::finished, this, [this, r] {
        r->deleteLater();
        if (r->error() != QNetworkReply::NoError) {
            emit failed(tr("%1 did not give this phone a certificate: %2").arg(m_provider.name, r->errorString()));
            return;
        }
        const QByteArray pem = r->readAll();
        const QList<QSslCertificate> certs = QSslCertificate::fromData(pem);
        const int keyStart = pem.indexOf("-----BEGIN RSA PRIVATE KEY-----") >= 0 ? pem.indexOf("-----BEGIN RSA PRIVATE KEY-----")
                                                                                 : pem.indexOf("-----BEGIN PRIVATE KEY-----");
        const int keyEndMarker = pem.indexOf("PRIVATE KEY-----", keyStart + 20);
        if (certs.isEmpty() || keyStart < 0 || keyEndMarker < 0) {
            emit failed(tr("%1 sent a certificate this app cannot read.").arg(m_provider.name));
            return;
        }
        const QByteArray key = pem.mid(keyStart, keyEndMarker + 16 - keyStart);
        emit certificateReady(certs.first().toPem(), key, certs.first().expiryDate());
    });
}

}
