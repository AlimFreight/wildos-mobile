#include "screensaver.h"

#include <QDBusConnection>

ScreenSaver::ScreenSaver(QObject *parent)
    : QObject(parent)
{
    // "loginctl lock-session" and logind's own idle handling send Lock.
    QDBusConnection::systemBus().connect("org.freedesktop.login1", "/org/freedesktop/login1/session/auto",
                                         "org.freedesktop.login1.Session", "Lock", this,
                                         SLOT(onLoginLock()));
}

bool ScreenSaver::registerOnBus()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerService("org.gnome.ScreenSaver")) {
        return false;
    }
    return bus.registerObject("/org/gnome/ScreenSaver", this,
                              QDBusConnection::ExportAllSlots | QDBusConnection::ExportScriptableSignals);
}

void ScreenSaver::setLocked(bool locked)
{
    if (locked == m_locked) {
        return;
    }
    m_locked = locked;
    if (locked) {
        m_lockedSince = QDateTime::currentDateTime();
    }
    emit lockedChanged();
    emit ActiveChanged(locked);
}

void ScreenSaver::Lock() { setLocked(true); }
// GNOME's meaning: true locks and blanks, false lights the screen again
// (still locked).
void ScreenSaver::SetActive(bool active)
{
    if (active) {
        setLocked(true);
        emit sleepRequested();
    } else {
        emit wakeRequested();
    }
}

void ScreenSaver::SimulateUserActivity() { emit wakeRequested(); }
bool ScreenSaver::GetActive() { return m_locked; }

uint ScreenSaver::GetActiveTime()
{
    return m_locked ? uint(m_lockedSince.secsTo(QDateTime::currentDateTime())) : 0;
}

void ScreenSaver::onLoginLock() { setLocked(true); }
