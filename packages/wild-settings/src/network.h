// Wi-Fi and internet through NetworkManager's D-Bus API. The active
// session may change Wi-Fi without a password (NetworkManager's own polkit
// rules), so nothing here needs the helper.
#pragma once

#include <QDBusObjectPath>
#include <QObject>
#include <QTimer>
#include <QVariantList>

class Network : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool wifiAvailable READ wifiAvailable NOTIFY changed)
    Q_PROPERTY(bool wifiEnabled READ wifiEnabled NOTIFY changed)
    Q_PROPERTY(bool wifiHardwareEnabled READ wifiHardwareEnabled NOTIFY changed)
    Q_PROPERTY(QString connectedSsid READ connectedSsid NOTIFY changed)
    Q_PROPERTY(QString connectingSsid READ connectingSsid NOTIFY changed)
    // While joining: 1 associating and checking the password, 2 getting an
    // IP address; 0 otherwise.
    Q_PROPERTY(int connectStage READ connectStage NOTIFY changed)
    // The last network a join to failed, and what to tell the person, until
    // the next join.
    Q_PROPERTY(QString failedSsid READ failedSsid NOTIFY changed)
    Q_PROPERTY(QString failedMessage READ failedMessage NOTIFY changed)
    Q_PROPERTY(bool wiredConnected READ wiredConnected NOTIFY changed)
    Q_PROPERTY(bool online READ online NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(QVariantList networks READ networks NOTIFY changed)
    Q_PROPERTY(QVariantList otherConnections READ otherConnections NOTIFY changed)
    Q_PROPERTY(bool scanning READ scanning NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    // Airplane mode as gnome-settings-daemon's rfkill plugin keeps it, the
    // same switch as the shell's tile.
    Q_PROPERTY(bool airplaneMode READ airplaneMode NOTIFY airplaneChanged)
    // A modem NetworkManager manages, and its radio switch (WwanEnabled),
    // the same one as the pull-down's Data tile.
    Q_PROPERTY(bool hasModem READ hasModem NOTIFY changed)
    Q_PROPERTY(bool mobileData READ mobileData NOTIFY changed)
public:
    explicit Network(QObject *parent = nullptr);

    bool wifiAvailable() const { return !m_wifiDevice.isEmpty(); }
    bool wifiEnabled() const { return m_wifiEnabled; }
    bool wifiHardwareEnabled() const { return m_wifiHardware; }
    QString connectedSsid() const { return m_connectedSsid; }
    QString connectingSsid() const { return m_connectingSsid; }
    int connectStage() const { return m_connectStage; }
    QString failedSsid() const { return m_failedSsid; }
    QString failedMessage() const { return m_failedMessage; }
    bool wiredConnected() const { return m_wired; }
    bool online() const { return m_online; }
    QString summary() const;
    QVariantList networks() const { return m_networks; }
    QVariantList otherConnections() const { return m_other; }
    bool scanning() const { return m_scanning; }
    QString error() const { return m_error; }
    bool airplaneMode() const { return m_airplane; }
    Q_INVOKABLE void setAirplaneMode(bool on);
    bool hasModem() const { return m_hasModem; }
    bool mobileData() const { return m_wwanEnabled; }
    Q_INVOKABLE void setMobileData(bool on);

    Q_INVOKABLE void setWifiEnabled(bool on);
    Q_INVOKABLE void scan();
    // Joins a network: a saved one is brought up as it is; otherwise a new
    // connection is made with the password (empty for open networks).
    // hidden: the network does not broadcast its name, so NetworkManager
    // asks for it by name (Add network).
    Q_INVOKABLE void connectTo(const QString &ssid, const QString &password, bool hidden = false);
    // Joins a new network as the join page describes it. Keys:
    //   hidden     bool
    //   security   open, owe, psk (WPA2 or WPA3 Personal, whichever the
    //              network offers), sae (WPA3 Personal only) or eap
    //              (802.1X: WPA2 or WPA3 Enterprise)
    //   password   the network's password, or the account's for eap
    //   eap        peap or ttls; the inner method is MSCHAPv2
    //   identity, anonymousIdentity
    //   caCert     system (the phone's trusted authorities), none (do not
    //              check the server) or a certificate file's path
    //   domain     the server's name must end in it (with system or a file)
    Q_INVOKABLE void join(const QString &ssid, const QVariantMap &options);
    // Certificate files the person could pick for an enterprise network:
    // .pem, .crt and .cer in Downloads and Documents.
    Q_INVOKABLE QStringList certificateFiles() const;
    Q_INVOKABLE void disconnectWifi();
    Q_INVOKABLE void forget(const QString &ssid);
    Q_INVOKABLE bool isSaved(const QString &ssid) const;
    // One network's IP, DNS and address (Wi-Fi board, details): from its saved
    // connection, and live values when it is the one in use. Keys: saved,
    // connected, ipManual, address, router, mask, ipv6, dnsManual, dns (a
    // list), privateMac, mac.
    Q_INVOKABLE QVariantMap details(const QString &ssid) const;
    // Saves what the details page changed (the same keys) and applies it at
    // once if the network is in use. Reports through changed() and error.
    Q_INVOKABLE void saveDetails(const QString &ssid, const QVariantMap &values);
    Q_INVOKABLE void clearError();

signals:
    void changed();
    void errorChanged();
    void airplaneChanged();
    void connectFailed(const QString &ssid, const QString &message);

private slots:
    void scheduleRefresh();
    void refresh();
    void refreshAirplane();

private:
    QString savedConnectionFor(const QString &ssid) const;
    void setError(const QString &message);

    QString m_wifiDevice;
    bool m_wifiEnabled = false;
    bool m_wifiHardware = true;
    bool m_wired = false;
    bool m_online = false;
    bool m_scanning = false;
    QString m_connectedSsid;
    QString m_connectingSsid;
    int m_connectStage = 0;
    // The join this page asked for, followed through the device's states.
    QString m_joinSsid;
    bool m_joinSeen = false;
    bool m_joinEnterprise = false;
    QString m_failedSsid;
    QString m_failedMessage;
    QVariantList m_networks;
    QVariantList m_other;
    QHash<QString, QString> m_saved; // ssid -> connection path
    QString m_error;
    QTimer m_refresh;
    bool m_airplane = false;
    bool m_hasModem = false;
    bool m_wwanEnabled = false;
};
