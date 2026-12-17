#pragma once

// Platform level 2 (proposed): VPNs for apps, Android's VpnService model on
// NetworkManager. The broker, outside the sandbox and running as the
// person, imports the app's WireGuard or OpenVPN configuration into
// NetworkManager as a connection only that person may use, and lets the app
// connect, disconnect and remove only the connections it made. The tunnel
// belongs to the system, so it outlives the app and the shell shows it.
//
// Always-on and "Block connections without VPN" are written to
// ~/.config/wildos/vpn.conf and applied by wildos-mobile-base's root
// script (wildos-vpn-lockdown), which NetworkManager's dispatcher and a
// path unit on /run/wildos-vpn/apply run.

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QSet>

#include <functional>

class QLocalSocket;

class VpnService : public QObject
{
public:
    VpnService(const QString &appId, QObject *parent);
    ~VpnService() override;

    using Reply = std::function<void(const QJsonObject &)>;
    // req["action"]: list, import, connect, disconnect, remove, always-on, watch.
    // The caller has already checked the person allowed the app (prompted
    // permission "vpn").
    void handle(const QJsonObject &req, QLocalSocket *socket, const Reply &reply);

private:
    QJsonObject status() const;
    QStringList owned() const;
    void setOwned(const QStringList &uuids) const;
    bool owns(const QString &uuid) const { return owned().contains(uuid); }
    void importConfig(const QJsonObject &req, const Reply &reply);
    void alwaysOn(const QJsonObject &req, const Reply &reply);
    void startMonitor();

    QString m_appId;
    QProcess *m_monitor = nullptr;
    QList<QPointer<QLocalSocket>> m_watchers;
};
