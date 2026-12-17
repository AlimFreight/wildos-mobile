// The modem and SIM through ModemManager's D-Bus API, and the mobile data
// connection (access point name, roaming) through NetworkManager, for the
// Mobile network, SIMs and SIM PIN pages. The radio switch for data stays
// Network's (WwanEnabled), the same as the pull-down's Data tile. Data use
// is counted, and emergency alert channels kept on the modem, by
// wild-mobile (helper/), which runs with Settings closed.
#pragma once

#include <QList>
#include <QObject>
#include <QPair>
#include <QTimer>
#include <QVariantList>

class Mobile : public QObject
{
    Q_OBJECT
    // ModemManager has a modem. The Pixel's is not driven yet, so it has none.
    Q_PROPERTY(bool present READ present NOTIFY changed)
    Q_PROPERTY(bool simPresent READ simPresent NOTIFY changed)
    // What the SIM asks for before it can be used: "", "pin", "puk" or
    // "other" (a network or SIM lock Wild OS cannot unlock).
    Q_PROPERTY(QString lock READ lock NOTIFY changed)
    Q_PROPERTY(int pinRetries READ pinRetries NOTIFY changed)
    Q_PROPERTY(int pukRetries READ pukRetries NOTIFY changed)
    // Use SIM: the modem enabled (or on its way there).
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    // The SIM asks for its PIN when the phone starts.
    Q_PROPERTY(bool simLocked READ simLocked NOTIFY changed)
    Q_PROPERTY(QString operatorName READ operatorName NOTIFY changed)
    // A line for the row that opens Mobile network: the carrier, or why
    // there is none.
    Q_PROPERTY(QString status READ status NOTIFY changed)
    // "5G", "4G", "3G" or "2G": the newest kind of network the modem may
    // use, from its current modes; the ones it can use at all.
    Q_PROPERTY(QString networkType READ networkType NOTIFY changed)
    Q_PROPERTY(QStringList networkTypes READ networkTypes NOTIFY changed)
    Q_PROPERTY(bool allow2g READ allow2g NOTIFY changed)
    // A network picked by hand (Select network automatically off), until
    // the modem is probed again.
    Q_PROPERTY(QString manualNetwork READ manualNetwork NOTIFY changed)
    Q_PROPERTY(QVariantList networks READ networks NOTIFY networksChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY networksChanged)
    // NetworkManager's mobile broadband connection.
    Q_PROPERTY(bool hasConnection READ hasConnection NOTIFY changed)
    Q_PROPERTY(bool roaming READ roaming NOTIFY changed)
    Q_PROPERTY(QString apn READ apn NOTIFY changed)
    // The APN comes from the carrier's entry in mobile-broadband-provider-info,
    // found by the SIM's network code (gsm.auto-config).
    Q_PROPERTY(bool apnAuto READ apnAuto NOTIFY changed)
    // The modem passes cell broadcasts (emergency alerts) to ModemManager.
    Q_PROPERTY(bool cellBroadcast READ cellBroadcast NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
public:
    explicit Mobile(QObject *parent = nullptr);

    bool present() const { return !m_modem.isEmpty(); }
    bool simPresent() const { return !m_sim.isEmpty(); }
    QString lock() const;
    int pinRetries() const { return m_pinRetries; }
    int pukRetries() const { return m_pukRetries; }
    bool enabled() const;
    bool simLocked() const;
    QString operatorName() const { return m_operator; }
    QString status() const;
    QString networkType() const;
    QStringList networkTypes() const;
    bool allow2g() const;
    QString manualNetwork() const { return m_manualName; }
    QVariantList networks() const { return m_networks; }
    bool scanning() const { return m_scanning; }
    bool hasConnection() const { return !m_connection.isEmpty(); }
    bool roaming() const { return !m_homeOnly; }
    QString apn() const { return m_apn; }
    bool apnAuto() const { return m_apnAuto; }
    bool cellBroadcast() const { return m_cellBroadcast; }
    bool busy() const { return m_busy > 0; }
    QString error() const { return m_error; }

    // Why a row cannot be used now, or "" when it can. need is what the
    // row asks of the modem:
    //   modem      a modem at all
    //   inserted   a SIM in it, locked or not
    //   sim        a SIM that is unlocked and a modem that is up
    //   on         all that and Use SIM on
    Q_INVOKABLE QString why(const QString &need) const;

    Q_INVOKABLE void setEnabled(bool on);
    Q_INVOKABLE void setNetworkType(const QString &type);
    Q_INVOKABLE void setAllow2g(bool on);
    Q_INVOKABLE void setRoaming(bool on);
    // An empty APN goes back to the carrier's from the SIM.
    Q_INVOKABLE void setApn(const QString &apn);
    Q_INVOKABLE void setSimLock(bool on, const QString &pin);
    Q_INVOKABLE void changePin(const QString &oldPin, const QString &newPin);
    Q_INVOKABLE void unlock(const QString &pin);
    Q_INVOKABLE void unlockWithPuk(const QString &puk, const QString &newPin);
    // Looks for networks in range (a minute or two); networks fills in.
    Q_INVOKABLE void scanNetworks();
    // Registers with one network by its code, or automatically with "".
    Q_INVOKABLE void selectNetwork(const QString &code, const QString &name);
    Q_INVOKABLE void clearError();

signals:
    void changed();
    void networksChanged();
    void errorChanged();

private slots:
    void scheduleRefresh();
    void refresh();

private:
    void refreshConnection();
    void ensureConnection();
    void applyModes(uint newest, bool with2g);
    uint supportedGenerations() const;
    void mmCall(const QString &path, const QString &iface, const QString &method, const QVariantList &args,
                int timeoutMs, const QString &failure);
    void setError(const QString &message);
    QString explain(const QString &dbusName, const QString &message, const QString &failure) const;
    void loadManual();
    void saveManual(const QString &code, const QString &name);

    QString m_modem;
    QString m_sim;
    int m_state = 0;
    uint m_failedReason = 0;
    uint m_unlockRequired = 0;
    int m_pinRetries = -1;
    int m_pukRetries = -1;
    uint m_facilityLocks = 0;
    QString m_operator;
    QList<QPair<uint, uint>> m_supported;
    QPair<uint, uint> m_current{0, 0};
    bool m_cellBroadcast = false;
    QString m_manualCode;
    QString m_manualName;
    QVariantList m_networks;
    bool m_scanning = false;

    QString m_connection;
    QString m_connectionUuid;
    bool m_homeOnly = true;
    QString m_apn;
    bool m_apnAuto = true;
    bool m_creating = false;

    int m_busy = 0;
    QString m_error;
    QTimer m_refresh;
};
