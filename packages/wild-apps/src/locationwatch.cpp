#include "locationwatch.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusVariant>

namespace {
const char *SERVICE = "org.freedesktop.GeoClue2";
const char *CLIENT = "org.freedesktop.GeoClue2.Client";
}

LocationWatch::LocationWatch(const QString &appId, QObject *parent)
    : QObject(parent), m_appId(appId)
{
}

LocationWatch::~LocationWatch()
{
    stop();
}

uint LocationWatch::level(const QString &accuracy)
{
    // GClueAccuracyLevel: country 1, city 4, neighbourhood 5, street 6, exact 8.
    if (accuracy == u"country") {
        return 1;
    }
    if (accuracy == u"city") {
        return 4;
    }
    if (accuracy == u"street") {
        return 6;
    }
    return 8;
}

bool LocationWatch::start(const QString &accuracy, int intervalMs)
{
    auto bus = QDBusConnection::systemBus();
    QDBusInterface manager(SERVICE, "/org/freedesktop/GeoClue2/Manager", "org.freedesktop.GeoClue2.Manager", bus);
    const QDBusReply<QDBusObjectPath> client = manager.call("GetClient");
    if (!client.isValid()) {
        return false;
    }
    m_client = client.value().path();
    QDBusInterface props(SERVICE, m_client, "org.freedesktop.DBus.Properties", bus);
    props.call("Set", CLIENT, "DesktopId", QVariant::fromValue(QDBusVariant(m_appId)));
    props.call("Set", CLIENT, "RequestedAccuracyLevel", QVariant::fromValue(QDBusVariant(level(accuracy))));
    // GeoClue counts in whole seconds; 0 means every update it has.
    props.call("Set", CLIENT, "TimeThreshold", QVariant::fromValue(QDBusVariant(uint(qMax(0, intervalMs) / 1000))));
    bus.connect(SERVICE, m_client, CLIENT, "LocationUpdated", this,
                SLOT(onLocationUpdated(QDBusObjectPath, QDBusObjectPath)));
    QDBusInterface c(SERVICE, m_client, CLIENT, bus);
    if (c.call("Start").type() == QDBusMessage::ErrorMessage) {
        stop();
        return false;
    }
    return true;
}

void LocationWatch::stop()
{
    if (m_client.isEmpty()) {
        return;
    }
    auto bus = QDBusConnection::systemBus();
    bus.disconnect(SERVICE, m_client, CLIENT, "LocationUpdated", this,
                   SLOT(onLocationUpdated(QDBusObjectPath, QDBusObjectPath)));
    QDBusInterface c(SERVICE, m_client, CLIENT, bus);
    c.call("Stop");
    QDBusInterface manager(SERVICE, "/org/freedesktop/GeoClue2/Manager", "org.freedesktop.GeoClue2.Manager", bus);
    manager.call("DeleteClient", QVariant::fromValue(QDBusObjectPath(m_client)));
    m_client.clear();
}

QJsonObject LocationWatch::current() const
{
    if (m_client.isEmpty()) {
        return {};
    }
    QDBusInterface c(SERVICE, m_client, CLIENT, QDBusConnection::systemBus());
    const QString loc = c.property("Location").value<QDBusObjectPath>().path();
    return loc.isEmpty() || loc == u"/" ? QJsonObject() : read(loc);
}

QJsonObject LocationWatch::read(const QString &locationPath) const
{
    QDBusInterface l(SERVICE, locationPath, "org.freedesktop.GeoClue2.Location", QDBusConnection::systemBus());
    QJsonObject fix{{"latitude", l.property("Latitude").toDouble()},
                    {"longitude", l.property("Longitude").toDouble()},
                    {"accuracy", l.property("Accuracy").toDouble()}};
    // GeoClue gives -1 for speed and heading it does not know, and the
    // lowest double for an unknown altitude; those are left out.
    const double speed = l.property("Speed").toDouble();
    const double heading = l.property("Heading").toDouble();
    const double altitude = l.property("Altitude").toDouble();
    if (speed >= 0) {
        fix.insert("speed", speed);
    }
    if (heading >= 0) {
        fix.insert("heading", heading);
    }
    if (altitude > -1e10) {
        fix.insert("altitude", altitude);
    }
    const QVariant ts = l.property("Timestamp");
    const QDBusArgument arg = ts.value<QDBusArgument>();
    if (arg.currentType() == QDBusArgument::StructureType) {
        quint64 seconds = 0;
        quint64 micros = 0;
        arg.beginStructure();
        arg >> seconds >> micros;
        arg.endStructure();
        fix.insert("timestamp", double(seconds) * 1000.0 + double(micros) / 1000.0);
    }
    return fix;
}

void LocationWatch::onLocationUpdated(const QDBusObjectPath &, const QDBusObjectPath &newPath)
{
    emit updated(read(newPath.path()));
}
