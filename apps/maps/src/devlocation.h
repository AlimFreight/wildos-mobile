#pragma once

// DEVELOPMENT ONLY. A simulated position for testing directions on the
// emulator, which has no GPS. It is off unless the file
// ~/.dev-simulated-location exists in the app's own data directory (put
// there from outside the sandbox; the app never writes it). While it is on,
// the map says so in a banner that cannot be hidden, and real fixes from
// the platform are ignored. The file holds "latitude,longitude" for the
// starting point. When a route is followed, the position drives along it at
// a steady speed for the mode, once a second, like a phone's GPS would.

#include "geometry/point2d.hpp"

#include <QObject>
#include <QString>
#include <QTimer>

#include <vector>

class DevLocation : public QObject
{
    Q_OBJECT
public:
    DevLocation();
    bool enabled() const { return m_enabled; }
    void start();
    void follow(const std::vector<m2::PointD> &route, const QString &mode);
    void stopFollowing();

signals:
    void moved(double latitude, double longitude, double bearing, double speed);

private:
    void tick();

    bool m_enabled = false;
    m2::PointD m_here;
    std::vector<m2::PointD> m_route;
    size_t m_segment = 0;
    double m_speed = 0;
    double m_bearing = -1;
    QTimer m_timer;
};
