// Emergency alerts (cell broadcast): ModemManager hands over each message on
// the channels wild-mobile set on the modem (Settings > Safety and emergency
// > Emergency alerts), and the shell shows it over everything, the lock
// screen too, with the alert tone on the alarm stream (silent mode does not
// hush it) and, when Vibration is on, the alert vibration.
#pragma once

#include <QDBusObjectPath>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QVariantMap>

class EmergencyAlerts : public QObject
{
    Q_OBJECT
    // { title, text, level } of the alert on screen; empty with none.
    Q_PROPERTY(QVariantMap current READ current NOTIFY changed)
public:
    explicit EmergencyAlerts(QObject *parent = nullptr);

    QVariantMap current() const { return m_current; }
    Q_INVOKABLE void dismiss();

signals:
    void changed();

private slots:
    void cbmAdded(const QDBusObjectPath &path);
    void modemsChanged();

private:
    void watchModems();
    void show(const QString &path);
    void alertSound(bool on);

    QSet<QString> m_seen;
    QList<QVariantMap> m_queue;
    QVariantMap m_current;
    QPointer<QProcess> m_tone;
    uint m_vibration = 0;
};
