#include "modem.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>

static const char *kRoot = "/org/freedesktop/ModemManager1";

Modem::Modem(QObject *parent)
    : QObject(parent)
    , m_watcher(Service, QDBusConnection::systemBus(),
                QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration)
{
    qDBusRegisterMetaType<DBusInterfaces>();
    qDBusRegisterMetaType<DBusManagedObjects>();
    auto bus = QDBusConnection::systemBus();
    connect(&m_watcher, &QDBusServiceWatcher::serviceRegistered, this, &Modem::rescan);
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, &Modem::rescan);
    bus.connect(Service, kRoot, "org.freedesktop.DBus.ObjectManager", "InterfacesAdded",
                this, SLOT(onObjectsChanged()));
    bus.connect(Service, kRoot, "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved",
                this, SLOT(onObjectsChanged()));
    rescan();
}

QVariantMap Modem::properties(const QString &path, const QString &iface)
{
    auto msg = QDBusMessage::createMethodCall(Service, path, "org.freedesktop.DBus.Properties", "GetAll");
    msg << iface;
    const QDBusReply<QVariantMap> reply = QDBusConnection::systemBus().call(msg, QDBus::Block, 3000);
    return reply.isValid() ? reply.value() : QVariantMap();
}

void Modem::onObjectsChanged()
{
    rescan();
}

void Modem::onPropertiesChanged()
{
    readState();
}

void Modem::rescan()
{
    QString found;
    auto msg = QDBusMessage::createMethodCall(Service, kRoot, "org.freedesktop.DBus.ObjectManager",
                                              "GetManagedObjects");
    // ModemManager is not started for this; if it is not running there is
    // no modem to talk to.
    msg.setAutoStartService(false);
    const QDBusReply<DBusManagedObjects> reply = QDBusConnection::systemBus().call(msg, QDBus::Block, 3000);
    if (reply.isValid()) {
        const auto objects = reply.value();
        for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
            if (it.value().contains(ModemIface)) {
                found = it.key().path();
                break;
            }
        }
    }
    if (found != m_path) {
        auto bus = QDBusConnection::systemBus();
        if (!m_path.isEmpty()) {
            bus.disconnect(Service, m_path, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                           this, SLOT(onPropertiesChanged()));
        }
        m_path = found;
        if (!m_path.isEmpty()) {
            bus.connect(Service, m_path, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                        this, SLOT(onPropertiesChanged()));
        }
        emit modemChanged();
    }
    readState();
}

void Modem::readState()
{
    int state = 0, reason = 0;
    QString op;
    if (!m_path.isEmpty()) {
        const QVariantMap p = properties(m_path, ModemIface);
        state = p.value("State").toInt();
        reason = p.value("StateFailedReason").toInt();
        op = properties(m_path, Modem3gppIface).value("OperatorName").toString();
    }
    if (state != m_state || reason != m_failedReason || op != m_operator) {
        m_state = state;
        m_failedReason = reason;
        m_operator = op;
    }
    emit changed();
}

QString Modem::status() const
{
    if (!present()) {
        return tr("No mobile modem found on this phone");
    }
    // MMModemState and MMModemStateFailedReason.
    if (m_state == -1) {
        return m_failedReason == 2 ? tr("No SIM card") : tr("The mobile modem is not working");
    }
    switch (m_state) {
    case 2: return tr("SIM card is locked");
    case 3: return tr("Mobile network is turned off");
    case 1: case 4: case 5: return tr("Starting the mobile modem");
    case 6: case 7: return tr("Looking for a mobile network");
    }
    return m_operator.isEmpty() ? tr("Connected") : m_operator;
}
