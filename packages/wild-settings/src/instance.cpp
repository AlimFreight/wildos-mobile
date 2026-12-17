#include "instance.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>

static const char *SERVICE = "org.wildos.Settings";
static const char *PATH = "/org/wildos/Settings";

Instance::Instance(QObject *parent)
    : QObject(parent)
{
}

bool Instance::claim(const QStringList &args)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return true;
    }
    bus.registerObject(PATH, this, QDBusConnection::ExportScriptableSlots);
    const auto reply = bus.interface()->registerService(SERVICE, QDBusConnectionInterface::DontQueueService,
                                                        QDBusConnectionInterface::DontAllowReplacement);
    if (reply.isValid() && reply.value() == QDBusConnectionInterface::ServiceRegistered) {
        return true;
    }
    QDBusInterface first(SERVICE, PATH, SERVICE, bus);
    QDBusReply<void> r = first.call("Open", args, qEnvironmentVariable("XDG_ACTIVATION_TOKEN"));
    // If the first instance is stuck, carry on as a second window rather
    // than show nothing.
    return !r.isValid();
}

void Instance::Open(const QStringList &args, const QString &activationToken)
{
    if (activationToken.isEmpty()) {
        qunsetenv("XDG_ACTIVATION_TOKEN");
    } else {
        qputenv("XDG_ACTIVATION_TOKEN", activationToken.toUtf8());
    }
    emit openRequested(args);
}
