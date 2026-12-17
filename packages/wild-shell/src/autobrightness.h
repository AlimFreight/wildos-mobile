// Adaptive brightness: the backlight follows the room's light from the
// ambient light sensor (net.hadess.SensorProxy), while the screen is on and
// display/adaptiveBrightness is on. Moving the brightness by hand while it
// is on shifts the whole curve by that much, and the shift is kept, as
// Android learns a person's preference.
#pragma once

#include <QObject>
#include <QTimer>

class Power;
class System;
class QVariantAnimation;

class AutoBrightness : public QObject
{
    Q_OBJECT
public:
    AutoBrightness(System *system, Power *power, QObject *parent = nullptr);

private slots:
    void sensorChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void update();
    void claim(bool on);
    void follow(double lux, bool now);
    static int curve(double lux);

    System *m_system;
    Power *m_power;
    bool m_claimed = false;
    double m_lux = -1;
    int m_target = -1;
    QVariantAnimation *m_ramp = nullptr;
    // A change of light waits this long before the screen follows, so a
    // passing shadow or a hand over the sensor does not make it pump.
    QTimer m_settle;
};
