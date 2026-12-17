// Asynchronous D-Bus helpers for the shell's GUI thread. Each call returns
// at once; the callback runs on the event loop when the reply comes, and is
// dropped if the context object has gone. A QDBusInterface would introspect
// the remote object, synchronously, every time one is made.
#pragma once

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QVariantMap>
#include <functional>

namespace DBusAsync {

inline const char *PROPS = "org.freedesktop.DBus.Properties";

// autoStart false never activates a service that is not running.
inline void call(const QDBusConnection &bus, const QString &service, const QString &path,
                 const QString &iface, const QString &method, const QVariantList &args = {},
                 QObject *ctx = nullptr, std::function<void(const QDBusMessage &)> done = {},
                 bool autoStart = true, int timeout = 25000)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(service, path, iface, method);
    msg.setArguments(args);
    msg.setAutoStartService(autoStart);
    QDBusPendingCall pending = bus.asyncCall(msg, timeout);
    if (!done || !ctx) {
        return;
    }
    auto *w = new QDBusPendingCallWatcher(pending, ctx);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, ctx, [w, done] {
        w->deleteLater();
        done(w->reply());
    });
}

inline QVariantMap toMap(const QVariant &v)
{
    QVariantMap m;
    if (v.canConvert<QDBusArgument>()) {
        v.value<QDBusArgument>() >> m;
    } else {
        m = v.toMap();
    }
    return m;
}

// Unwraps a property value: variants nested in D-Bus arguments.
inline QVariant plain(const QVariant &v)
{
    if (v.userType() == qMetaTypeId<QDBusVariant>()) {
        return v.value<QDBusVariant>().variant();
    }
    return v;
}

inline void getAll(const QDBusConnection &bus, const QString &service, const QString &path,
                   const QString &iface, QObject *ctx, std::function<void(const QVariantMap &)> done,
                   bool autoStart = true)
{
    call(bus, service, path, PROPS, "GetAll", {iface}, ctx,
         [done](const QDBusMessage &reply) {
             QVariantMap props;
             if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
                 props = toMap(reply.arguments().first());
             }
             done(props);
         }, autoStart);
}

inline void get(const QDBusConnection &bus, const QString &service, const QString &path,
                const QString &iface, const QString &name, QObject *ctx,
                std::function<void(const QVariant &)> done)
{
    call(bus, service, path, PROPS, "Get", {iface, name}, ctx, [done](const QDBusMessage &reply) {
        QVariant v;
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            v = plain(reply.arguments().first());
        }
        done(v);
    });
}

inline void set(const QDBusConnection &bus, const QString &service, const QString &path,
                const QString &iface, const QString &name, const QVariant &value)
{
    call(bus, service, path, PROPS, "Set", {iface, name, QVariant::fromValue(QDBusVariant(value))});
}

} // namespace DBusAsync
