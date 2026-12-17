// org.gnome.ScreenSaver, so loginctl lock-session and the session's daemons
// can lock the phone, and an app (a call that rings) can wake the screen.
#pragma once

#include <QDateTime>
#include <QObject>

class ScreenSaver : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.gnome.ScreenSaver")
    Q_PROPERTY(bool locked READ locked WRITE setLocked NOTIFY lockedChanged)
public:
    explicit ScreenSaver(QObject *parent = nullptr);
    bool registerOnBus();

    bool locked() const { return m_locked; }
    void setLocked(bool locked);

public slots:
    // D-Bus API
    void Lock();
    void SetActive(bool active);
    bool GetActive();
    uint GetActiveTime();
    // Turns the screen on, locked, as GNOME's screen shield does.
    void SimulateUserActivity();

signals:
    void lockedChanged();
    Q_SCRIPTABLE void ActiveChanged(bool active);
    // For the power policy (power.h): screen on, or off and locked.
    void wakeRequested();
    void sleepRequested();

private slots:
    void onLoginLock();

private:
    bool m_locked = true;
    QDateTime m_lockedSince = QDateTime::currentDateTime();
};
