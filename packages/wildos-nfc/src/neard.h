// neard on the system bus: the session's NDEF and Wi-Fi handover agent, and
// the adapter's poll loop, which runs only while polling is wanted (the
// phone unlocked with the screen on) and starts again after a tag is taken
// away. neard itself never polls on its own (/etc/neard/main.conf).
#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

#include <functional>

// org.neard.NDEFAgent: neard sends the whole NDEF message of a tag that has
// a record of a registered type.
class NdefAgent : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.neard.NDEFAgent")
public:
    using QObject::QObject;

public slots:
    Q_NOREPLY void GetNDEF(const QVariantMap &values);
    Q_NOREPLY void Release();

signals:
    void received(const QByteArray &ndef);
};

// org.neard.HandoverAgent for the "wifi" carrier. neard needs one: without
// it a tag with a Wi-Fi credential (application/vnd.wfa.wsc) fails to parse
// at all, and no NDEF agent hears of it. neard waits for the reply with its
// main loop blocked, so it comes at once.
class WifiHandoverAgent : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.neard.HandoverAgent")
public:
    using QObject::QObject;

public slots:
    void PushOOB(const QVariantMap &values);
    QVariantMap RequestOOB(const QVariantMap &values);
    Q_NOREPLY void Release();

signals:
    void received(const QByteArray &wsc);
};

class Neard : public QObject
{
    Q_OBJECT
public:
    explicit Neard(QObject *parent = nullptr);

    // Poll while true; stop at once when false.
    void setWanted(bool wanted);

signals:
    void ndefReceived(const QByteArray &ndef);
    void wscReceived(const QByteArray &wsc);

private slots:
    void onNeardUp();
    void onNeardDown();
    void onInterfacesAdded(const QDBusMessage &msg);
    void onInterfacesRemoved(const QDBusMessage &msg);
    void onPropertiesChanged(const QDBusMessage &msg);
    void reconcile();

private:
    struct Adapter {
        bool powered = false;
        bool polling = false;
        // A StartPollLoop or StopPollLoop is on its way.
        bool busy = false;
        int failures = 0;
    };

    void registerAgents();
    void loadObjects();
    void addInterfaces(const QString &path, const QStringList &interfaces, const QVariantMap &adapterProps);
    void startPolling(const QString &path);
    void stopPolling(const QString &path);
    void setPowered(const QString &path, bool on, std::function<void()> then);
    void retryLater(const QString &path);
    void scheduleReconcile();

    QDBusConnection m_bus;
    NdefAgent m_ndefAgent;
    WifiHandoverAgent m_handoverAgent;
    bool m_up = false;
    bool m_wanted = false;
    QHash<QString, Adapter> m_adapters;
    // Tags and peer devices in the field, by object path. Polling cannot
    // start again until neard has dropped them.
    QSet<QString> m_targets;
    QTimer m_reconcile;
    QTimer m_retry;
};
