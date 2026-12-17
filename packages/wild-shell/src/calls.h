// Whether there is a phone call, from ModemManager's call objects. The
// power policy keeps the phone awake through a call and turns the screen
// on for one that rings; the app with the call keeps running in the
// background. Without a modem nothing is ever in progress.
#pragma once

#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDateTime>
#include <QHash>
#include <QObject>

class Calls : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(bool ringing READ ringing NOTIFY changed)
public:
    explicit Calls(QObject *parent = nullptr);

    // Dialling, ringing, connected or held.
    bool active() const;
    // Ringing in or waiting.
    bool ringing() const;
    // Ends every call that is dialling, ringing out or connected (Settings
    // > Accessibility > Power button ends call).
    void hangUp();

signals:
    void changed();
    // An incoming call started ringing.
    void incoming();

private slots:
    void callAdded(const QDBusObjectPath &path);
    void callDeleted(const QDBusObjectPath &path);
    void stateChanged(int oldState, int newState, uint reason, const QDBusMessage &message);
    void modemsChanged();
    void phoneRingingChanged(bool ringing);

private:
    void scan();
    void watchCall(const QString &path);
    void setState(const QString &path, int state);

    QHash<QString, int> m_calls;
    bool m_phoneRinging = false;
    // Do not disturb's exceptions for calls (modes.conf), as wild-phone
    // applies them: a call that may not ring does not light the screen.
    bool mayRing(const QString &number);
    QHash<QString, QDateTime> m_lastCallFrom;
};
