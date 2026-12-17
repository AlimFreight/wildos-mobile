#include "inhibit.h"

#include "dbusasync.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusServiceWatcher>
#include <QLoggingCategory>
#include <QPointer>

using namespace DBusAsync;

Q_LOGGING_CATEGORY(lcInhibit, "wild.shell.inhibit", QtInfoMsg)

namespace {

const QString SM = QStringLiteral("org.gnome.SessionManager");
const QString SM_PATH = QStringLiteral("/org/gnome/SessionManager");

// Asks gnome-session for an inhibitor; done gets its cookie, 0 on failure.
void sessionInhibit(const QString &appId, const QString &reason, uint flags, QObject *ctx,
                    std::function<void(uint)> done)
{
    call(QDBusConnection::sessionBus(), SM, SM_PATH, SM, QStringLiteral("Inhibit"),
         {appId.isEmpty() ? QStringLiteral("unknown") : appId, 0u, reason, flags}, ctx,
         [done, appId](const QDBusMessage &reply) {
             const uint cookie = reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()
                 ? reply.arguments().first().toUInt() : 0;
             if (!cookie) {
                 qCWarning(lcInhibit, "gnome-session refused an inhibitor for %s: %s", qPrintable(appId),
                           qPrintable(reply.errorMessage()));
             }
             done(cookie);
         });
}

void sessionUninhibit(uint cookie)
{
    if (cookie) {
        call(QDBusConnection::sessionBus(), SM, SM_PATH, SM, QStringLiteral("Uninhibit"), {cookie});
    }
}

// The portal's Request for one inhibitor: Close() is how the app (or
// xdg-desktop-portal, when the app goes) gives it up.
class InhibitRequest : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
public:
    InhibitRequest(const QString &path, const QString &appId, QObject *parent)
        : QObject(parent), m_path(path), m_appId(appId)
    {
    }
    void setCookie(uint cookie)
    {
        m_cookie = cookie;
        if (m_closed) {
            finish();
        }
    }

public slots:
    void Close()
    {
        m_closed = true;
        if (m_cookie) {
            finish();
        }
    }

private:
    void finish()
    {
        qCInfo(lcInhibit, "released for %s", qPrintable(m_appId));
        sessionUninhibit(m_cookie);
        m_cookie = 0;
        QDBusConnection::sessionBus().unregisterObject(m_path);
        deleteLater();
    }

    QString m_path;
    QString m_appId;
    uint m_cookie = 0;
    bool m_closed = false;
};

} // namespace

InhibitPortal::InhibitPortal(QObject *parent)
    : QDBusAbstractAdaptor(parent)
{
}

void InhibitPortal::Inhibit(const QDBusObjectPath &handle, const QString &appId, const QString &, uint flags,
                            const QVariantMap &options)
{
    const QString reason = options.value(QStringLiteral("reason")).toString();
    qCInfo(lcInhibit, "portal: %s keeps %s%s (%s)", qPrintable(appId.isEmpty() ? QStringLiteral("an app") : appId),
           flags & Inhibitors::Idle ? "the screen on" : "",
           flags & Inhibitors::Suspend ? (flags & Inhibitors::Idle ? " and the phone awake" : "the phone awake") : "",
           qPrintable(reason));
    auto *request = new InhibitRequest(handle.path(), appId, this);
    QDBusConnection::sessionBus().registerObject(handle.path(), request, QDBusConnection::ExportAllSlots);
    QPointer<InhibitRequest> guard(request);
    sessionInhibit(appId, reason, flags & (Inhibitors::Suspend | Inhibitors::Idle), this, [guard](uint cookie) {
        if (guard) {
            guard->setCookie(cookie);
        } else {
            sessionUninhibit(cookie);
        }
    });
}

uint InhibitPortal::CreateMonitor(const QDBusObjectPath &, const QDBusObjectPath &, const QString &,
                                  const QString &, QVariantMap &)
{
    return 2;
}

void InhibitPortal::QueryEndResponse(const QDBusObjectPath &)
{
}

ScreenSaverInhibit::ScreenSaverInhibit(QObject *parent)
    : QObject(parent)
{
    m_watcher = new QDBusServiceWatcher(this);
    m_watcher->setConnection(QDBusConnection::sessionBus());
    m_watcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    // An app that leaves the bus gives up what it held.
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &owner) {
        const auto cookies = m_held.keys();
        for (uint cookie : cookies) {
            if (m_held.value(cookie).owner == owner) {
                release(cookie);
            }
        }
        m_watcher->removeWatchedService(owner);
    });
}

bool ScreenSaverInhibit::registerOnBus()
{
    auto bus = QDBusConnection::sessionBus();
    // gsd-screensaver-proxy answers here on a GNOME desktop; then it is its.
    if (bus.interface()->isServiceRegistered(QStringLiteral("org.freedesktop.ScreenSaver"))) {
        return false;
    }
    bus.registerObject(QStringLiteral("/org/freedesktop/ScreenSaver"), this, QDBusConnection::ExportAllSlots);
    bus.registerObject(QStringLiteral("/ScreenSaver"), this, QDBusConnection::ExportAllSlots);
    return bus.registerService(QStringLiteral("org.freedesktop.ScreenSaver"));
}

uint ScreenSaverInhibit::Inhibit(const QString &application, const QString &reason)
{
    const uint cookie = m_next++;
    const QString owner = calledFromDBus() ? message().service() : QString();
    m_held.insert(cookie, {owner, 0});
    if (!owner.isEmpty()) {
        m_watcher->addWatchedService(owner);
    }
    qCInfo(lcInhibit, "screensaver: %s keeps the screen on (%s)", qPrintable(application), qPrintable(reason));
    sessionInhibit(application, reason, Inhibitors::Idle, this, [this, cookie](uint session) {
        if (m_held.contains(cookie)) {
            m_held[cookie].session = session;
        } else {
            sessionUninhibit(session);
        }
    });
    return cookie;
}

void ScreenSaverInhibit::UnInhibit(uint cookie)
{
    release(cookie);
}

void ScreenSaverInhibit::release(uint cookie)
{
    if (!m_held.contains(cookie)) {
        return;
    }
    // Not answered yet: the reply above sees it gone and lets go then.
    sessionUninhibit(m_held.take(cookie).session);
}

#include "inhibit.moc"
