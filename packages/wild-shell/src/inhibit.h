// Keeping the screen on (or the phone awake) for an app: navigation, a
// video, a call. Two ways in, both ending in gnome-session's inhibitors,
// which Power (power.h) already follows for the screen timeout and suspend:
//
//   org.freedesktop.impl.portal.Inhibit   the shell's portal backend, for
//                                         apps that ask xdg-desktop-portal
//   org.freedesktop.ScreenSaver           Inhibit and UnInhibit, for apps
//                                         and browsers that ask directly,
//                                         when nothing else answers there
//
// An inhibitor goes when the app withdraws it or leaves the bus.
#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusContext>
#include <QDBusObjectPath>
#include <QHash>
#include <QObject>
#include <QVariantMap>

class QDBusServiceWatcher;

namespace Inhibitors {
// gnome-session's flags, which the portal's match: 4 suspend, 8 idle.
enum : uint { Logout = 1, SwitchUser = 2, Suspend = 4, Idle = 8 };
}

class InhibitPortal : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Inhibit")
public:
    explicit InhibitPortal(QObject *parent);

public slots:
    void Inhibit(const QDBusObjectPath &handle, const QString &appId, const QString &window, uint flags,
                 const QVariantMap &options);
    // Session state monitoring (logout and the like) means nothing on a
    // phone; the portal is told it is not available.
    uint CreateMonitor(const QDBusObjectPath &handle, const QDBusObjectPath &session, const QString &appId,
                       const QString &window, QVariantMap &results);
    void QueryEndResponse(const QDBusObjectPath &session);
};

class ScreenSaverInhibit : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")
public:
    explicit ScreenSaverInhibit(QObject *parent = nullptr);
    // Takes org.freedesktop.ScreenSaver if nobody has it.
    bool registerOnBus();

public slots:
    uint Inhibit(const QString &application, const QString &reason);
    void UnInhibit(uint cookie);

private:
    struct Held {
        QString owner;
        uint session = 0;
    };
    void release(uint cookie);

    QHash<uint, Held> m_held;
    uint m_next = 1;
    QDBusServiceWatcher *m_watcher = nullptr;
};
