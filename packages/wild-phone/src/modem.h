// Finds the phone's modem through ModemManager on the system bus and says,
// in words a person can act on, whether calls and texts can work. The same
// file is used by Phone and Messages.
#pragma once

#include <QDBusObjectPath>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QVariantMap>

using DBusInterfaces = QMap<QString, QVariantMap>;
using DBusManagedObjects = QMap<QDBusObjectPath, DBusInterfaces>;
Q_DECLARE_METATYPE(DBusInterfaces)
Q_DECLARE_METATYPE(DBusManagedObjects)

class Modem : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool present READ present NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString operatorName READ operatorName NOTIFY changed)
public:
    static constexpr const char *Service = "org.freedesktop.ModemManager1";
    static constexpr const char *ModemIface = "org.freedesktop.ModemManager1.Modem";
    static constexpr const char *VoiceIface = "org.freedesktop.ModemManager1.Modem.Voice";
    static constexpr const char *MessagingIface = "org.freedesktop.ModemManager1.Modem.Messaging";
    static constexpr const char *Modem3gppIface = "org.freedesktop.ModemManager1.Modem.Modem3gpp";

    explicit Modem(QObject *parent = nullptr);

    bool present() const { return !m_path.isEmpty(); }
    // Registered on a network, so calls and texts can go out.
    bool ready() const { return present() && m_state >= 8; }
    QString status() const;
    QString operatorName() const { return m_operator; }
    QString path() const { return m_path; }

    // Reads every property of an interface on a ModemManager object.
    static QVariantMap properties(const QString &path, const QString &iface);

signals:
    void changed();
    // The modem came or went; managers re-read their calls or messages.
    void modemChanged();

private slots:
    void onObjectsChanged();
    void onPropertiesChanged();

private:
    void rescan();
    void readState();

    QString m_path;
    int m_state = 0;
    int m_failedReason = 0;
    QString m_operator;
    QDBusServiceWatcher m_watcher;
};
