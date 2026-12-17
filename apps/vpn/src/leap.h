// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// A LEAP VPN provider (RiseupVPN, CalyxVPN): the bootstrap Bitmask does in
// pkg/vpn/bonafide, rewritten for Qt. The provider's API gives the list of
// gateways and their places (eip-service.json, API version 3) and, with no
// account, a client certificate that is valid for a few weeks; with those
// this builds an OpenVPN configuration the phone's NetworkManager runs.

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSslCertificate>
#include <QStringList>

class QNetworkAccessManager;
class QNetworkReply;

namespace leap
{

struct Provider
{
    QString id;          // riseup
    QString name;        // Riseup
    QString apiUrl;      // https://api.black.riseup.net/
    QString geoUrl;      // menshen's /json, which sorts gateways for where the phone is
    QString caFile;      // the provider's root, bundled as Bitmask bundles it
    QString caSha256;    // and its fingerprint, checked against provider.json when it changes
    QString providerJson;
    QString donateUrl;
    QString infoUrl;
};

// Bitmask's providers/vendor.conf, for the providers that need no account.
QList<Provider> knownProviders();

struct Gateway
{
    QString host;
    QString ip;
    QString location; // key into locations
    QStringList ports;
    QStringList protocols;
};

struct Location
{
    QString key;
    QString name;
    QString countryCode;
    int timezone = 0;
};

struct Service
{
    QList<Gateway> gateways;
    QList<Location> locations;
    QJsonObject openvpn; // openvpn_configuration from eip-service.json
    QByteArray raw;      // as fetched, to keep for the next start
};

std::optional<Service> parseService(const QByteArray &json, QString *error);

// Bitmask's timezone heuristic (gateways.go, tzDistance): gateways in the
// time zones nearest the phone's first.
QList<Gateway> byTimezone(const QList<Gateway> &all, const QList<Location> &locations, int offsetHours);

// The OpenVPN configuration for the given gateways, in the order to try
// them, with the provider's CA and the client certificate and key inline.
// UDP first on each gateway as Bitmask does, never port 53 (Bitmask issue 796).
QString openvpnConfig(const Service &service, const QList<Gateway> &gateways, const QByteArray &caPem,
                      const QByteArray &certPem, const QByteArray &keyPem, bool udp = true);

class Client : public QObject
{
    Q_OBJECT
public:
    Client(const Provider &provider, QNetworkAccessManager *net, QObject *parent = nullptr);

    // eip-service.json, then the geolocation service's order if it answers.
    void fetchService();
    // A fresh anonymous client certificate and key (PEM, both in one reply).
    void fetchCertificate();

    const Provider &provider() const { return m_provider; }
    QByteArray caPem() const { return m_ca; }

signals:
    void serviceReady(const leap::Service &service, const QStringList &recommendedHosts);
    void certificateReady(const QByteArray &certPem, const QByteArray &keyPem, const QDateTime &expires);
    void failed(const QString &why);

private:
    QNetworkReply *get(const QString &path, bool post = false);
    bool checkCa();

    Provider m_provider;
    QNetworkAccessManager *m_net;
    QByteArray m_ca;
    QList<QSslCertificate> m_roots;
};

}
