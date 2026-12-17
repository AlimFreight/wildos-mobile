// Connected devices: Bluetooth through BlueZ's D-Bus API (org.bluez).
// Settings registers its own pairing agent while it runs, so a passkey to
// compare or a PIN to type shows in Settings instead of being accepted
// blindly.
#pragma once

#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QObject>
#include <QTimer>
#include <QVariantList>

class Bluetooth;

// org.bluez.Agent1, exported at /org/wildos/Settings/BluetoothAgent.
class BluetoothAgent : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")
public:
    explicit BluetoothAgent(Bluetooth *owner);

public slots:
    Q_SCRIPTABLE void Release();
    Q_SCRIPTABLE QString RequestPinCode(const QDBusObjectPath &device);
    Q_SCRIPTABLE void DisplayPinCode(const QDBusObjectPath &device, const QString &pincode);
    Q_SCRIPTABLE uint RequestPasskey(const QDBusObjectPath &device);
    Q_SCRIPTABLE void DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered);
    Q_SCRIPTABLE void RequestConfirmation(const QDBusObjectPath &device, uint passkey);
    Q_SCRIPTABLE void RequestAuthorization(const QDBusObjectPath &device);
    Q_SCRIPTABLE void AuthorizeService(const QDBusObjectPath &device, const QString &uuid);
    Q_SCRIPTABLE void Cancel();

private:
    Bluetooth *m_owner;
};

class Bluetooth : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool powered READ powered NOTIFY changed)
    Q_PROPERTY(bool blocked READ blocked NOTIFY changed)
    Q_PROPERTY(bool discovering READ discovering NOTIFY changed)
    Q_PROPERTY(QString adapterName READ adapterName NOTIFY changed)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(QString busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // A pairing waiting on the person: { device, name, kind, code }.
    // kind: confirm (compare code), pin (type a PIN), passkey (type a
    // number), display (type code on the other device), authorize.
    Q_PROPERTY(QVariantMap request READ request NOTIFY requestChanged)
public:
    explicit Bluetooth(QObject *parent = nullptr);

    bool available() const { return !m_adapter.isEmpty(); }
    bool powered() const { return m_powered; }
    bool blocked() const { return m_blocked; }
    bool discovering() const { return m_discovering; }
    QString adapterName() const { return m_adapterName; }
    QVariantList devices() const { return m_devices; }
    QString summary() const;
    QString busy() const { return m_busy; }
    QString error() const { return m_error; }
    QVariantMap request() const { return m_request; }

    Q_INVOKABLE void setPowered(bool on);
    Q_INVOKABLE void startDiscovery();
    Q_INVOKABLE void stopDiscovery();
    // Other devices can find and pair with the phone; BlueZ turns it off by
    // itself after the timeout, so a crash never leaves the phone visible.
    Q_INVOKABLE void setDiscoverable(bool on, int timeoutSeconds = 300);
    Q_INVOKABLE void pair(const QString &device);
    Q_INVOKABLE void connectDevice(const QString &device);
    Q_INVOKABLE void disconnectDevice(const QString &device);
    Q_INVOKABLE void forget(const QString &device);
    Q_INVOKABLE void rename(const QString &device, const QString &name);
    // Answers the pairing request: accept, with the PIN or passkey typed.
    Q_INVOKABLE void answer(bool accept, const QString &text = {});
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void clearError();

    // Called by the agent.
    void ask(const QDBusMessage &msg, const QString &device, const QString &kind, const QString &code);
    void cancelRequest();

signals:
    void changed();
    void requestChanged();

private:
    void call(const QString &device, const QString &method, const QString &busyFor);
    void registerAgent();
    void setError(const QString &e);
    QString deviceName(const QString &path) const;

    QString m_adapter;
    QString m_adapterName;
    bool m_powered = false;
    bool m_blocked = false;
    bool m_discovering = false;
    QVariantList m_devices;
    QString m_busy;
    QString m_error;
    QVariantMap m_request;
    QDBusMessage m_pending;
    bool m_agentRegistered = false;
    BluetoothAgent *m_agent;
    QTimer m_refresh;
};
