// The permission prompt ("<App> wants to use your microphone").
//
// Two ways in, both on the session bus under org.wildos.Shell.Portal:
//  - org.freedesktop.impl.portal.Access at /org/freedesktop/portal/desktop,
//    the backend xdg-desktop-portal calls when a sandboxed app first asks
//    for the camera, microphone or location (wild-portals.conf points the
//    Access interface here).
//  - org.wildos.Shell.Permissions at /org/wildos/Shell/Permissions, a small
//    API for Wild OS's own apps that are not sandboxed:
//      Ask(s app_id, s resource, s reason) -> (s answer)
//    resource is camera, microphone or location; answer is once,
//    while-using or deny.
//
// Requests queue and show one at a time. See docs/decisions.md.
#pragma once

#include <QDBusContext>
#include <QDBusMessage>
#include <QObject>
#include <QVariantMap>

class QDBusServiceWatcher;
class ToplevelModel;

class Permissions : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_PROPERTY(bool pending READ pending NOTIFY currentChanged)
    Q_PROPERTY(QString appId READ appId NOTIFY currentChanged)
    Q_PROPERTY(QString resource READ resource NOTIFY currentChanged)
    Q_PROPERTY(QString reason READ reason NOTIFY currentChanged)
    Q_PROPERTY(QString fallbackTitle READ fallbackTitle NOTIFY currentChanged)
public:
    explicit Permissions(ToplevelModel *windows, QObject *parent = nullptr);
    bool registerOnBus();

    bool pending() const { return !m_queue.isEmpty(); }
    QString appId() const { return pending() ? m_queue.first().appId : QString(); }
    QString resource() const { return pending() ? m_queue.first().resource : QString(); }
    QString reason() const { return pending() ? m_queue.first().reason : QString(); }
    QString fallbackTitle() const { return pending() ? m_queue.first().title : QString(); }

    // once, while-using or deny.
    Q_INVOKABLE void answer(const QString &choice);

    // Called by the D-Bus adaptors.
    void ask(const QDBusMessage &message, bool portal, const QString &handle, const QString &appId,
             const QString &resource, const QString &reason, const QString &title);
    void cancel(const QString &handle);

signals:
    void currentChanged();

private slots:
    void permissionStoreChanged(const QDBusMessage &message);
    void windowsChanged();
    void askerGone(const QString &service);

private:
    struct Request {
        QDBusMessage message;
        bool portal = false;
        QString handle;
        QString appId;
        QString resource;
        QString reason;
        QString title;
    };
    struct Grant {
        QString appId;
        QString table;
        QString id;
        bool once = false;
    };

    void reply(const Request &request, const QString &choice);
    void forget(const Grant &grant);
    void next();

    ToplevelModel *m_windows;
    QList<Request> m_queue;
    QList<Grant> m_grants;
    QDBusServiceWatcher *m_askers;
};
