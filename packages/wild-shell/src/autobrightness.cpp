#include "autobrightness.h"

#include "dbusasync.h"
#include "power.h"
#include "system.h"

#include <QDBusConnection>
#include <QLoggingCategory>
#include <QVariantAnimation>
#include <QtMath>

Q_LOGGING_CATEGORY(lcAutoBright, "wild.shell.brightness")

static const char *Service = "net.hadess.SensorProxy";
static const char *Path = "/net/hadess/SensorProxy";
static const char *Iface = "net.hadess.SensorProxy";

AutoBrightness::AutoBrightness(System *system, Power *power, QObject *parent)
    : QObject(parent)
    , m_system(system)
    , m_power(power)
{
    QDBusConnection::systemBus().connect(QString::fromLatin1(Service), QString::fromLatin1(Path),
                                         QStringLiteral("org.freedesktop.DBus.Properties"),
                                         QStringLiteral("PropertiesChanged"), this,
                                         SLOT(sensorChanged(QString, QVariantMap, QStringList)));
    m_settle.setSingleShot(true);
    m_settle.setInterval(1500);
    connect(&m_settle, &QTimer::timeout, this, [this] { follow(m_lux, false); });
    connect(m_power, &Power::screenOnChanged, this, &AutoBrightness::update);
    connect(m_system, &System::settingsChanged, this, &AutoBrightness::update);
    // A level picked by hand is the curve plus what the person wants on top;
    // keep that difference for every light level after.
    connect(m_system, &System::brightnessChosen, this, [this](int percent) {
        if (!m_claimed || m_lux < 0) {
            return;
        }
        if (m_ramp) {
            m_ramp->stop();
        }
        m_system->setAdaptiveOffset(percent - curve(m_lux));
        m_target = percent;
        qCInfo(lcAutoBright, "chosen %d%% at %.1f lux: offset %d", percent, m_lux, m_system->adaptiveOffset());
    });
    update();
}

void AutoBrightness::update()
{
    claim(m_power->screenOn() && m_system->adaptiveBrightness());
}

void AutoBrightness::claim(bool on)
{
    if (on == m_claimed) {
        return;
    }
    m_claimed = on;
    m_settle.stop();
    if (!on && m_ramp) {
        m_ramp->stop();
    }
    // The sensor is only read while claimed; with the screen off it is not,
    // which is also when the proxy pauses it.
    DBusAsync::call(QDBusConnection::systemBus(), QString::fromLatin1(Service), QString::fromLatin1(Path),
                    QString::fromLatin1(Iface), on ? QStringLiteral("ClaimLight") : QStringLiteral("ReleaseLight"),
                    {}, this, [this, on](const QDBusMessage &reply) {
                        if (reply.type() == QDBusMessage::ErrorMessage || !on) {
                            return;
                        }
                        // The level at the moment of claiming: the screen
                        // comes on at the right brightness, not after a wait.
                        DBusAsync::get(QDBusConnection::systemBus(), QString::fromLatin1(Service),
                                       QString::fromLatin1(Path), QString::fromLatin1(Iface),
                                       QStringLiteral("LightLevel"), this, [this](const QVariant &v) {
                                           if (m_claimed && v.isValid()) {
                                               m_lux = v.toDouble();
                                               follow(m_lux, true);
                                           }
                                       });
                    });
}

void AutoBrightness::sensorChanged(const QString &interface, const QVariantMap &changed, const QStringList &)
{
    if (!m_claimed || interface != QLatin1String(Iface) || !changed.contains(QStringLiteral("LightLevel"))) {
        return;
    }
    m_lux = DBusAsync::plain(changed.value(QStringLiteral("LightLevel"))).toDouble();
    m_settle.start();
}

// Room light to backlight, on a log scale as the eye sees it: a dark room
// about 20%, a lit room about 50%, daylight indoors 70%, sun full. The
// earlier curve (6% in the dark, 35% in a lit room) left a new phone too
// dim to read at a desk.
int AutoBrightness::curve(double lux)
{
    static const QList<QPair<double, double>> points = {
        {0.0, 20}, {1.0, 28}, {5.0, 38}, {20.0, 50}, {80.0, 60}, {300.0, 70}, {1500.0, 85}, {8000.0, 100}};
    const double x = qLn(1.0 + qMax(0.0, lux));
    for (int i = 1; i < points.size(); ++i) {
        const double x0 = qLn(1.0 + points[i - 1].first);
        const double x1 = qLn(1.0 + points[i].first);
        if (x <= x1) {
            const double t = (x - x0) / (x1 - x0);
            return qRound(points[i - 1].second + t * (points[i].second - points[i - 1].second));
        }
    }
    return 100;
}

void AutoBrightness::follow(double lux, bool now)
{
    if (!m_claimed || lux < 0) {
        return;
    }
    const int target = qBound(1, curve(lux) + m_system->adaptiveOffset(), 100);
    // Small changes are left alone, so the screen does not creep.
    if (!now && m_target >= 0 && qAbs(target - m_target) < 3) {
        return;
    }
    m_target = target;
    const int from = m_system->brightness();
    if (now || from == target) {
        m_system->setAdaptiveBrightness(target);
        return;
    }
    if (!m_ramp) {
        m_ramp = new QVariantAnimation(this);
        m_ramp->setEasingCurve(QEasingCurve::InOutQuad);
        connect(m_ramp, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
            if (m_claimed) {
                m_system->setAdaptiveBrightness(v.toInt());
            }
        });
    }
    m_ramp->stop();
    m_ramp->setStartValue(from);
    m_ramp->setEndValue(target);
    // Brighter quickly, darker slowly, as the eye adapts.
    m_ramp->setDuration(target > from ? 800 : 2500);
    m_ramp->start();
}
