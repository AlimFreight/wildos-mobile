#include "bluetooth.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QFile>

namespace {
const QString BLUEZ = "org.bluez";
const QString ADAPTER = "org.bluez.Adapter1";
const QString DEVICE = "org.bluez.Device1";
const QString PROPS = "org.freedesktop.DBus.Properties";
const QString AGENT_PATH = "/org/wildos/Settings/BluetoothAgent";

using PropMap = QMap<QString, QVariantMap>;
using ObjectMap = QMap<QDBusObjectPath, PropMap>;

// What a device is, from BlueZ's Icon property, in words.
QString kindOf(const QString &icon)
{
    if (icon.startsWith("audio-headset") || icon.startsWith("audio-headphones")) return QObject::tr("Headphones");
    if (icon.startsWith("audio")) return QObject::tr("Speaker");
    if (icon.startsWith("input-keyboard")) return QObject::tr("Keyboard");
    if (icon.startsWith("input-mouse")) return QObject::tr("Mouse");
    if (icon.startsWith("input-gaming")) return QObject::tr("Game controller");
    if (icon.startsWith("phone")) return QObject::tr("Phone");
    if (icon.startsWith("computer")) return QObject::tr("Computer");
    if (icon.startsWith("camera")) return QObject::tr("Camera");
    if (icon.startsWith("printer")) return QObject::tr("Printer");
    return {};
}

// rfkill soft block for Bluetooth, which BlueZ cannot lift by itself.
bool rfkillBlocked()
{
    for (int i = 0; i < 32; ++i) {
        QFile type(QStringLiteral("/sys/class/rfkill/rfkill%1/type").arg(i));
        if (!type.open(QIODevice::ReadOnly)) {
            continue;
        }
        if (type.readAll().trimmed() != "bluetooth") {
            continue;
        }
        QFile soft(QStringLiteral("/sys/class/rfkill/rfkill%1/soft").arg(i));
        if (soft.open(QIODevice::ReadOnly) && soft.readAll().trimmed() == "1") {
            return true;
        }
    }
    return false;
}
} // namespace

BluetoothAgent::BluetoothAgent(Bluetooth *owner)
    : QObject(owner)
    , m_owner(owner)
{
}

void BluetoothAgent::Release() {}

QString BluetoothAgent::RequestPinCode(const QDBusObjectPath &device)
{
    setDelayedReply(true);
    m_owner->ask(message(), device.path(), "pin", {});
    return {};
}

void BluetoothAgent::DisplayPinCode(const QDBusObjectPath &device, const QString &pincode)
{
    setDelayedReply(true);
    m_owner->ask(message(), device.path(), "display", pincode);
}

uint BluetoothAgent::RequestPasskey(const QDBusObjectPath &device)
{
    setDelayedReply(true);
    m_owner->ask(message(), device.path(), "passkey", {});
    return 0;
}

void BluetoothAgent::DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort)
{
    // Informational: BlueZ does not wait for a reply, so no delayed reply.
    m_owner->ask(QDBusMessage(), device.path(), "display", QStringLiteral("%1").arg(passkey, 6, 10, QChar('0')));
}

void BluetoothAgent::RequestConfirmation(const QDBusObjectPath &device, uint passkey)
{
    setDelayedReply(true);
    m_owner->ask(message(), device.path(), "confirm", QStringLiteral("%1").arg(passkey, 6, 10, QChar('0')));
}

void BluetoothAgent::RequestAuthorization(const QDBusObjectPath &device)
{
    setDelayedReply(true);
    m_owner->ask(message(), device.path(), "authorize", {});
}

void BluetoothAgent::AuthorizeService(const QDBusObjectPath &, const QString &)
{
    // Services of a device the person already paired: allowed, as on Android.
}

void BluetoothAgent::Cancel()
{
    m_owner->cancelRequest();
}

Bluetooth::Bluetooth(QObject *parent)
    : QObject(parent)
    , m_agent(new BluetoothAgent(this))
{
    qDBusRegisterMetaType<PropMap>();
    qDBusRegisterMetaType<ObjectMap>();
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(200);
    connect(&m_refresh, &QTimer::timeout, this, &Bluetooth::refresh);

    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(BLUEZ, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", &m_refresh, SLOT(start()));
    bus.connect(BLUEZ, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved", &m_refresh, SLOT(start()));
    // Every BlueZ object's property changes (an empty path matches them all).
    bus.connect(BLUEZ, QString(), PROPS, "PropertiesChanged", &m_refresh, SLOT(start()));
    bus.registerObject(AGENT_PATH, m_agent, QDBusConnection::ExportScriptableSlots);
    refresh();
}

QString Bluetooth::summary() const
{
    if (!available()) {
        return tr("No Bluetooth on this phone");
    }
    if (!m_powered) {
        return tr("Bluetooth is off");
    }
    QStringList connected;
    for (const QVariant &v : m_devices) {
        const QVariantMap d = v.toMap();
        if (d.value("connected").toBool()) {
            connected << d.value("name").toString();
        }
    }
    if (connected.isEmpty()) {
        return tr("On, nothing connected");
    }
    return connected.size() == 1 ? tr("Connected to %1").arg(connected.first())
                                 : tr("%1 devices connected").arg(connected.size());
}

void Bluetooth::refresh()
{
    QDBusMessage msg = QDBusMessage::createMethodCall(BLUEZ, "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects");
    QDBusReply<ObjectMap> reply = QDBusConnection::systemBus().call(msg, QDBus::Block, 2000);
    QString adapter;
    QVariantList devices;
    bool powered = false, discovering = false;
    QString adapterName;
    if (reply.isValid()) {
        const ObjectMap objects = reply.value();
        for (auto it = objects.begin(); it != objects.end(); ++it) {
            if (it.value().contains(ADAPTER) && adapter.isEmpty()) {
                const QVariantMap a = it.value().value(ADAPTER);
                adapter = it.key().path();
                powered = a.value("Powered").toBool();
                discovering = a.value("Discovering").toBool();
                adapterName = a.value("Alias").toString();
            }
        }
        for (auto it = objects.begin(); it != objects.end(); ++it) {
            if (!it.value().contains(DEVICE)) {
                continue;
            }
            const QVariantMap d = it.value().value(DEVICE);
            if (!adapter.isEmpty() && d.value("Adapter").value<QDBusObjectPath>().path() != adapter) {
                continue;
            }
            const bool paired = d.value("Paired").toBool() || d.value("Bonded").toBool();
            // Unnamed devices in range are noise; Android hides them too.
            if (!paired && !d.contains("Name")) {
                continue;
            }
            const QString icon = d.value("Icon").toString();
            devices << QVariantMap{
                {"path", it.key().path()},
                {"name", d.value("Alias", d.value("Name")).toString()},
                {"address", d.value("Address").toString()},
                {"icon", icon},
                {"kind", kindOf(icon)},
                {"paired", paired},
                {"connected", d.value("Connected").toBool()},
                {"trusted", d.value("Trusted").toBool()},
                {"rssi", d.value("RSSI", -200).toInt()},
                {"battery", it.value().contains("org.bluez.Battery1")
                     ? it.value().value("org.bluez.Battery1").value("Percentage").toInt() : -1},
            };
        }
    }
    std::sort(devices.begin(), devices.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap x = a.toMap(), y = b.toMap();
        if (x.value("connected").toBool() != y.value("connected").toBool()) return x.value("connected").toBool();
        if (x.value("rssi").toInt() != y.value("rssi").toInt()) return x.value("rssi").toInt() > y.value("rssi").toInt();
        return x.value("name").toString().localeAwareCompare(y.value("name").toString()) < 0;
    });
    m_adapter = adapter;
    m_adapterName = adapterName;
    m_powered = powered;
    m_discovering = discovering;
    m_blocked = rfkillBlocked();
    m_devices = devices;
    if (!m_adapter.isEmpty() && !m_agentRegistered) {
        registerAgent();
    }
    emit changed();
}

void Bluetooth::registerAgent()
{
    QDBusInterface mgr(BLUEZ, "/org/bluez", "org.bluez.AgentManager1", QDBusConnection::systemBus());
    QDBusReply<void> r = mgr.call("RegisterAgent", QVariant::fromValue(QDBusObjectPath(AGENT_PATH)), "KeyboardDisplay");
    if (r.isValid()) {
        mgr.call("RequestDefaultAgent", QVariant::fromValue(QDBusObjectPath(AGENT_PATH)));
        m_agentRegistered = true;
    }
}

void Bluetooth::setPowered(bool on)
{
    if (m_adapter.isEmpty()) {
        return;
    }
    QDBusInterface props(BLUEZ, m_adapter, PROPS, QDBusConnection::systemBus());
    QDBusReply<void> r = props.call("Set", ADAPTER, "Powered", QVariant::fromValue(QDBusVariant(on)));
    if (!r.isValid()) {
        setError(m_blocked ? tr("Bluetooth is blocked. Turn off aeroplane mode first.") : r.error().message());
    }
    refresh();
}

void Bluetooth::startDiscovery()
{
    if (m_adapter.isEmpty() || !m_powered) {
        return;
    }
    QDBusInterface a(BLUEZ, m_adapter, ADAPTER, QDBusConnection::systemBus());
    a.asyncCall("StartDiscovery");
}

void Bluetooth::stopDiscovery()
{
    if (m_adapter.isEmpty()) {
        return;
    }
    QDBusInterface a(BLUEZ, m_adapter, ADAPTER, QDBusConnection::systemBus());
    a.asyncCall("StopDiscovery");
}

void Bluetooth::setDiscoverable(bool on, int timeoutSeconds)
{
    if (m_adapter.isEmpty() || (on && !m_powered)) {
        return;
    }
    QDBusInterface props(BLUEZ, m_adapter, PROPS, QDBusConnection::systemBus());
    if (on) {
        props.call("Set", ADAPTER, "DiscoverableTimeout", QVariant::fromValue(QDBusVariant(uint(qMax(30, timeoutSeconds)))));
        props.call("Set", ADAPTER, "Pairable", QVariant::fromValue(QDBusVariant(true)));
    }
    props.asyncCall("Set", ADAPTER, "Discoverable", QVariant::fromValue(QDBusVariant(on)));
}

void Bluetooth::call(const QString &device, const QString &method, const QString &busyFor)
{
    m_busy = busyFor;
    emit changed();
    QDBusMessage msg = QDBusMessage::createMethodCall(BLUEZ, device, DEVICE, method);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, 60000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, method, device] {
        QDBusPendingReply<> r = *w;
        if (r.isError()) {
            const QString name = r.error().name();
            if (name.endsWith("AuthenticationCanceled") || name.endsWith("AuthenticationRejected")) {
                setError(tr("Pairing was cancelled."));
            } else if (name.endsWith("AuthenticationFailed")) {
                setError(tr("The codes did not match, so %1 was not paired.").arg(deviceName(device)));
            } else if (name.endsWith("AlreadyExists")) {
                // Paired already: nothing to say.
            } else {
                setError(tr("Could not reach %1. Make sure it is on and nearby.").arg(deviceName(device)));
            }
        } else if (method == "Pair") {
            // A paired device reconnects by itself, as on Android.
            QDBusInterface props(BLUEZ, device, PROPS, QDBusConnection::systemBus());
            props.call("Set", DEVICE, "Trusted", QVariant::fromValue(QDBusVariant(true)));
            QDBusMessage c = QDBusMessage::createMethodCall(BLUEZ, device, DEVICE, "Connect");
            QDBusConnection::systemBus().asyncCall(c, 30000);
        }
        m_busy.clear();
        w->deleteLater();
        refresh();
    });
}

void Bluetooth::pair(const QString &device)
{
    stopDiscovery();
    call(device, "Pair", device);
}

void Bluetooth::connectDevice(const QString &device) { call(device, "Connect", device); }

void Bluetooth::disconnectDevice(const QString &device) { call(device, "Disconnect", device); }

void Bluetooth::forget(const QString &device)
{
    if (m_adapter.isEmpty()) {
        return;
    }
    QDBusInterface a(BLUEZ, m_adapter, ADAPTER, QDBusConnection::systemBus());
    QDBusReply<void> r = a.call("RemoveDevice", QVariant::fromValue(QDBusObjectPath(device)));
    if (!r.isValid()) {
        setError(r.error().message());
    }
    refresh();
}

void Bluetooth::rename(const QString &device, const QString &name)
{
    QDBusInterface props(BLUEZ, device, PROPS, QDBusConnection::systemBus());
    props.call("Set", DEVICE, "Alias", QVariant::fromValue(QDBusVariant(name.trimmed())));
    refresh();
}

QString Bluetooth::deviceName(const QString &path) const
{
    for (const QVariant &v : m_devices) {
        if (v.toMap().value("path").toString() == path) {
            return v.toMap().value("name").toString();
        }
    }
    return tr("the device");
}

void Bluetooth::ask(const QDBusMessage &msg, const QString &device, const QString &kind, const QString &code)
{
    if (m_pending.type() == QDBusMessage::MethodCallMessage) {
        QDBusConnection::systemBus().send(m_pending.createErrorReply("org.bluez.Error.Canceled", "Replaced"));
    }
    m_pending = msg;
    m_request = {{"device", device}, {"name", deviceName(device)}, {"kind", kind}, {"code", code}};
    emit requestChanged();
}

void Bluetooth::answer(bool accept, const QString &text)
{
    if (m_pending.type() == QDBusMessage::MethodCallMessage) {
        QDBusMessage reply;
        const QString kind = m_request.value("kind").toString();
        if (!accept) {
            reply = m_pending.createErrorReply("org.bluez.Error.Rejected", "Rejected by the user");
        } else if (kind == "pin") {
            reply = m_pending.createReply(text.trimmed());
        } else if (kind == "passkey") {
            reply = m_pending.createReply(QVariant::fromValue(uint(text.trimmed().toUInt())));
        } else {
            reply = m_pending.createReply();
        }
        QDBusConnection::systemBus().send(reply);
    }
    m_pending = QDBusMessage();
    m_request.clear();
    emit requestChanged();
}

void Bluetooth::cancelRequest()
{
    m_pending = QDBusMessage();
    m_request.clear();
    emit requestChanged();
}

void Bluetooth::setError(const QString &e)
{
    m_error = e;
    emit changed();
}

void Bluetooth::clearError() { setError({}); }
