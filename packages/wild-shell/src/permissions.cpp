#include "permissions.h"

#include "inhibit.h"
#include "toplevels.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusServiceWatcher>
#include <QLoggingCategory>
#include <QSettings>

Q_LOGGING_CATEGORY(lcPermissions, "wild.shell.permissions")

static const char *SERVICE = "org.wildos.Shell.Portal";
static const char *STORE = "org.freedesktop.impl.portal.PermissionStore";
static const char *STORE_PATH = "/org/freedesktop/impl/portal/PermissionStore";

// Portal responses: 0 granted, 1 refused by the user, 2 closed without an
// answer (xdg-desktop-portal stores nothing and asks again next time).
enum { Granted = 0, Refused = 1, NoAnswer = 2 };

namespace {

// The portal's Request object for one open dialog, so the app (through
// xdg-desktop-portal) can withdraw its question.
class PortalRequest : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
public:
    PortalRequest(Permissions *permissions, const QString &handle)
        : QObject(permissions), m_permissions(permissions), m_handle(handle) {}

public slots:
    void Close()
    {
        m_permissions->cancel(m_handle);
        QDBusConnection::sessionBus().unregisterObject(m_handle);
        deleteLater();
    }

private:
    Permissions *m_permissions;
    QString m_handle;
};

class AccessPortal : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Access")
public:
    explicit AccessPortal(Permissions *permissions) : QObject(permissions), m_permissions(permissions) {}

public slots:
    uint AccessDialog(const QDBusObjectPath &handle, const QString &appId, const QString &parentWindow,
                      const QString &title, const QString &subtitle, const QString &body,
                      const QVariantMap &options, QVariantMap &results)
    {
        Q_UNUSED(parentWindow);
        Q_UNUSED(subtitle);
        Q_UNUSED(body);
        Q_UNUSED(results);
        // xdg-desktop-portal does not say which device it asks about, but
        // it always passes the device's symbolic icon.
        const QString icon = options.value("icon").toString();
        QString resource = "other";
        if (icon.startsWith("camera")) {
            resource = "camera";
        } else if (icon.startsWith("audio-input")) {
            resource = "microphone";
        } else if (icon.contains("location")) {
            resource = "location";
        }
        // The pull-down's Camera, Mic and Location switches (shell.conf
        // privacy/...) hold for apps outside the sandbox too. Answered as
        // closed, not refused, so xdg-desktop-portal stores nothing and asks
        // again once the switch is back on.
        if (resource != "other") {
            QSettings shell(QStringLiteral("wildos"), QStringLiteral("shell"));
            if (!shell.value("privacy/" + resource, false).toBool()) {
                qCInfo(lcPermissions, "%s asked for the %s while it is off", qPrintable(appId), qPrintable(resource));
                return NoAnswer;
            }
        }
        setDelayedReply(true);
        auto *request = new PortalRequest(m_permissions, handle.path());
        QDBusConnection::sessionBus().registerObject(handle.path(), request, QDBusConnection::ExportAllSlots);
        m_permissions->ask(message(), true, handle.path(), appId, resource, QString(), title);
        return 0;
    }

private:
    Permissions *m_permissions;
};

class PermissionsApi : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Shell.Permissions")
public:
    explicit PermissionsApi(Permissions *permissions) : QObject(permissions), m_permissions(permissions) {}

public slots:
    QString Ask(const QString &appId, const QString &resource, const QString &reason)
    {
        setDelayedReply(true);
        m_permissions->ask(message(), false, QString(), appId, resource, reason, QString());
        return QString();
    }

private:
    Permissions *m_permissions;
};

} // namespace

Permissions::Permissions(ToplevelModel *windows, QObject *parent)
    : QObject(parent)
    , m_windows(windows)
    , m_askers(new QDBusServiceWatcher(this))
{
    connect(m_windows, &ToplevelModel::countChanged, this, &Permissions::windowsChanged);
    // An app that asks and then ends (it crashed, or was closed with the
    // prompt up) leaves no one to answer. Its question stayed at the head
    // of the queue for good: the prompt showed for an app that was gone,
    // the home bar stayed hidden behind it and the next app never came to
    // the front (2026-11-27, Maps closed with its location prompt up).
    m_askers->setConnection(QDBusConnection::sessionBus());
    m_askers->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_askers, &QDBusServiceWatcher::serviceUnregistered, this, &Permissions::askerGone);
}

bool Permissions::registerOnBus()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerService(SERVICE)) {
        return false;
    }
    auto *portal = new AccessPortal(this);
    // The same object answers for Inhibit (inhibit.h).
    new InhibitPortal(portal);
    bus.registerObject("/org/freedesktop/portal/desktop", portal,
                       QDBusConnection::ExportAllSlots | QDBusConnection::ExportAdaptors);
    bus.registerObject("/org/wildos/Shell/Permissions", new PermissionsApi(this), QDBusConnection::ExportAllSlots);
    bus.connect(STORE, STORE_PATH, STORE, "Changed", this, SLOT(permissionStoreChanged(QDBusMessage)));
    return true;
}

void Permissions::ask(const QDBusMessage &message, bool portal, const QString &handle, const QString &appId,
                      const QString &resource, const QString &reason, const QString &title)
{
    Request r;
    r.message = message;
    r.portal = portal;
    r.handle = handle;
    r.appId = appId;
    r.resource = resource;
    r.reason = reason;
    r.title = title;
    m_queue.append(r);
    // The sender's unique name: for a portal request, xdg-desktop-portal,
    // which withdraws it itself (Close); for Ask, the app's own broker.
    if (!portal && !message.service().isEmpty()) {
        m_askers->addWatchedService(message.service());
    }
    if (m_queue.size() == 1) {
        emit currentChanged();
    }
}

void Permissions::cancel(const QString &handle)
{
    for (int i = 0; i < m_queue.size(); ++i) {
        if (m_queue.at(i).handle == handle) {
            const Request r = m_queue.takeAt(i);
            QDBusConnection::sessionBus().send(r.message.createReply(QVariantList{uint(NoAnswer), QVariantMap()}));
            if (i == 0) {
                emit currentChanged();
            }
            return;
        }
    }
}

void Permissions::askerGone(const QString &service)
{
    m_askers->removeWatchedService(service);
    bool headGone = false;
    for (int i = m_queue.size() - 1; i >= 0; --i) {
        const Request &r = m_queue.at(i);
        if (!r.portal && r.message.service() == service) {
            qCInfo(lcPermissions, "%s ended while asking for %s: question withdrawn",
                   qPrintable(r.appId), qPrintable(r.resource));
            headGone = headGone || i == 0;
            m_queue.removeAt(i);
        }
    }
    if (headGone) {
        emit currentChanged();
    }
}

void Permissions::answer(const QString &choice)
{
    if (m_queue.isEmpty()) {
        return;
    }
    const Request r = m_queue.takeFirst();
    reply(r, choice);
    emit currentChanged();
}

void Permissions::reply(const Request &r, const QString &choice)
{
    const bool allowed = choice == "once" || choice == "while-using";
    auto bus = QDBusConnection::sessionBus();
    if (!r.portal) {
        bus.send(r.message.createReply(QVariant(allowed ? choice : QStringLiteral("deny"))));
        return;
    }
    if (!r.handle.isEmpty()) {
        bus.unregisterObject(r.handle);
    }
    bus.send(r.message.createReply(QVariantList{uint(allowed ? Granted : Refused), QVariantMap()}));

    // xdg-desktop-portal remembers a grant for good. "Once" and "while
    // using" are kept to their word by taking the grant back from the
    // permission store: once as soon as it is written, the other when the
    // app's last window closes.
    if (allowed && !r.appId.isEmpty()) {
        Grant g;
        g.appId = r.appId;
        g.once = choice == "once";
        if (r.resource == "camera") {
            g.table = "devices";
            g.id = "camera";
        } else if (r.resource == "microphone") {
            g.table = "devices";
            g.id = "microphone";
        } else if (r.resource == "location") {
            g.table = "location";
            g.id = "location";
        }
        if (!g.table.isEmpty()) {
            m_grants.append(g);
        }
    }
}

void Permissions::forget(const Grant &grant)
{
    QDBusInterface store(STORE, STORE_PATH, STORE, QDBusConnection::sessionBus());
    store.asyncCall("DeletePermission", grant.table, grant.id, grant.appId);
}

void Permissions::permissionStoreChanged(const QDBusMessage &message)
{
    const QVariantList args = message.arguments();
    if (args.size() < 3 || args.at(2).toBool()) {
        return;
    }
    const QString table = args.at(0).toString();
    const QString id = args.at(1).toString();
    for (int i = m_grants.size() - 1; i >= 0; --i) {
        const Grant g = m_grants.at(i);
        if (g.once && g.table == table && g.id == id) {
            m_grants.removeAt(i);
            forget(g);
        }
    }
}

void Permissions::windowsChanged()
{
    for (int i = m_grants.size() - 1; i >= 0; --i) {
        const Grant g = m_grants.at(i);
        if (!g.once && !m_windows->hasApp(g.appId)) {
            m_grants.removeAt(i);
            forget(g);
        }
    }
}

#include "permissions.moc"
