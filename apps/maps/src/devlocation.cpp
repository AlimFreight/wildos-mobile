#include "devlocation.h"

#include "geometry/mercator.hpp"

#include <QDir>
#include <QFile>

#include <cmath>

DevLocation::DevLocation()
{
#ifndef WILD_MAPS_DEV_LOCATION
    return;
#endif
    QFile f(QDir::home().filePath(".dev-simulated-location"));
    m_enabled = f.exists();
    if (!m_enabled) {
        return;
    }
    // Trafalgar Square, unless the file says otherwise.
    double lat = 51.50803, lon = -0.12804;
    if (f.open(QIODevice::ReadOnly)) {
        const QStringList parts = QString::fromUtf8(f.readAll()).trimmed().split(',');
        bool okLat = false, okLon = false;
        if (parts.size() == 2) {
            const double a = parts[0].trimmed().toDouble(&okLat);
            const double b = parts[1].trimmed().toDouble(&okLon);
            if (okLat && okLon) {
                lat = a;
                lon = b;
            }
        }
    }
    qWarning("wild-maps: DEVELOPMENT simulated location is on (%f, %f)", lat, lon);
    m_here = mercator::FromLatLon(lat, lon);
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &DevLocation::tick);
}

void DevLocation::start()
{
    // Standing still is one fix, as the platform gives outside directions;
    // fixes every second come only while a route is followed.
    if (m_enabled) {
        tick();
    }
}

void DevLocation::follow(const std::vector<m2::PointD> &route, const QString &mode)
{
    if (!m_enabled || route.size() < 2) {
        return;
    }
    m_route = route;
    m_segment = 0;
    m_here = route.front();
    m_speed = mode == u"walk" ? 1.4 : mode == u"bike" ? 5.0 : 13.0;
    tick();
    m_timer.start();
}

void DevLocation::stopFollowing()
{
    m_route.clear();
    m_speed = 0;
    m_timer.stop();
}

void DevLocation::tick()
{
    double left = m_speed; // metres this second
    while (left > 0 && m_segment + 1 < m_route.size()) {
        const m2::PointD next = m_route[m_segment + 1];
        const double d = mercator::DistanceOnEarth(m_here, next);
        const double dx = next.x - m_here.x;
        const double dy = next.y - m_here.y;
        if (dx != 0 || dy != 0) {
            m_bearing = std::fmod(std::atan2(dx, dy) * 180.0 / M_PI + 360.0, 360.0);
        }
        if (d <= left) {
            m_here = next;
            left -= d;
            ++m_segment;
        } else {
            m_here = m_here + (next - m_here) * (left / d);
            left = 0;
        }
    }
    if (m_segment + 1 >= m_route.size()) {
        m_speed = 0;
    }
    const auto ll = mercator::ToLatLon(m_here);
    emit moved(ll.m_lat, ll.m_lon, m_bearing, m_speed);
}
