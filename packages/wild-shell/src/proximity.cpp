#include "proximity.h"

#include "dbusasync.h"

#include <QDBusConnection>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcProximity, "wild.shell.proximity")

static const char *Service = "net.hadess.SensorProxy";
static const char *Path = "/net/hadess/SensorProxy";
static const char *Iface = "net.hadess.SensorProxy";

Proximity::Proximity(QObject *parent)
    : QObject(parent)
{
    QDBusConnection::systemBus().connect(QString::fromLatin1(Service), QString::fromLatin1(Path),
                                         QStringLiteral("org.freedesktop.DBus.Properties"),
                                         QStringLiteral("PropertiesChanged"), this,
                                         SLOT(changed(QString, QVariantMap, QStringList)));
    DBusAsync::get(QDBusConnection::systemBus(), QString::fromLatin1(Service), QString::fromLatin1(Path),
                   QString::fromLatin1(Iface), QStringLiteral("HasProximity"), this,
                   [this](const QVariant &v) { m_has = v.toBool(); });
    // The 6T's sensor hub answers a claim in about 100 ms; past this the
    // tap goes through rather than leave the phone feeling dead.
    m_deadline.setSingleShot(true);
    m_deadline.setInterval(400);
    connect(&m_deadline, &QTimer::timeout, this, [this] {
        qCInfo(lcProximity, "no reading in time");
        answer(false);
    });
}

void Proximity::hold(bool on)
{
    if (on == m_held) {
        return;
    }
    m_held = on;
    if (on) {
        claim();
    } else {
        release();
        emit nearChanged();
    }
}

void Proximity::check(std::function<void(bool)> done)
{
    if (!m_has) {
        done(false);
        return;
    }
    // Already being read and settled: that reading is current.
    if (m_claims > 0 && !m_fresh) {
        done(m_near);
        return;
    }
    m_waiting << done;
    if (m_waiting.size() == 1) {
        claim();
        m_deadline.start();
    }
}

void Proximity::claim()
{
    if (m_claims++ > 0) {
        return;
    }
    m_fresh = true;
    DBusAsync::call(QDBusConnection::systemBus(), QString::fromLatin1(Service), QString::fromLatin1(Path),
                    QString::fromLatin1(Iface), QStringLiteral("ClaimProximity"), {}, this,
                    [this](const QDBusMessage &reply) {
                        if (reply.type() == QDBusMessage::ErrorMessage) {
                            qCWarning(lcProximity, "claim refused: %s", qPrintable(reply.errorMessage()));
                            answer(false);
                            return;
                        }
                        // The proxy signals only a change, so an unchanged
                        // reading is fetched once the sensor has had time
                        // to report.
                        QTimer::singleShot(150, this, &Proximity::readNow);
                    });
}

void Proximity::readNow()
{
    if (m_claims == 0) {
        return;
    }
    DBusAsync::get(QDBusConnection::systemBus(), QString::fromLatin1(Service), QString::fromLatin1(Path),
                   QString::fromLatin1(Iface), QStringLiteral("ProximityNear"), this, [this](const QVariant &v) {
                       if (m_claims == 0 || !m_fresh) {
                           return;
                       }
                       m_fresh = false;
                       const bool near = v.toBool();
                       if (!m_waiting.isEmpty()) {
                           m_near = near;
                           answer(near);
                       } else if (near != m_near) {
                           m_near = near;
                           emit nearChanged();
                       }
                   });
}

void Proximity::release()
{
    if (m_claims == 0 || --m_claims > 0) {
        return;
    }
    m_near = false;
    DBusAsync::call(QDBusConnection::systemBus(), QString::fromLatin1(Service), QString::fromLatin1(Path),
                    QString::fromLatin1(Iface), QStringLiteral("ReleaseProximity"));
}

void Proximity::changed(const QString &iface, const QVariantMap &props, const QStringList &)
{
    if (iface != QLatin1String(Iface)) {
        return;
    }
    if (props.contains(QStringLiteral("HasProximity"))) {
        m_has = props.value(QStringLiteral("HasProximity")).toBool();
    }
    if (!props.contains(QStringLiteral("ProximityNear")) || m_claims == 0) {
        return;
    }
    const bool near = props.value(QStringLiteral("ProximityNear")).toBool();
    m_fresh = false;
    if (!m_waiting.isEmpty()) {
        m_near = near;
        answer(near);
        return;
    }
    if (near != m_near) {
        m_near = near;
        qCInfo(lcProximity, "%s", near ? "near" : "far");
        emit nearChanged();
    }
}

void Proximity::answer(bool near)
{
    m_deadline.stop();
    const auto waiting = m_waiting;
    m_waiting.clear();
    if (!waiting.isEmpty()) {
        release();
    }
    for (const auto &done : waiting) {
        done(near);
    }
}
