#include "aml.h"

#include "modem.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QGeoPositionInfoSource>
#include <QSettings>
#include <QTimer>

EmergencyLocation::EmergencyLocation(Modem *modem, QObject *parent)
    : QObject(parent)
    , m_modem(modem)
{
}

bool EmergencyLocation::isEmergencyNumber(const QString &number)
{
    static const QStringList numbers = {"112", "999", "911", "000", "08", "110", "118", "119",
                                        "100", "101", "102", "103", "15", "17", "18", "061", "062"};
    return numbers.contains(number.trimmed());
}

void EmergencyLocation::callPlaced(const QString &number)
{
    if (!isEmergencyNumber(number)
        || !QSettings("wildos", "shell").value("safety/emergencyLocation", true).toBool()) {
        return;
    }
    m_number = number.trimmed();
    m_sent = false;
    m_source = QGeoPositionInfoSource::createDefaultSource(this);
    if (!m_source) {
        qWarning("wild-phone: no position source for emergency location");
        return;
    }
    m_source->setUpdateInterval(1000);
    // The best fix in twenty seconds, or the first good one sooner.
    connect(m_source, &QGeoPositionInfoSource::positionUpdated, this, [this](const QGeoPositionInfo &fix) {
        if (fix.hasAttribute(QGeoPositionInfo::HorizontalAccuracy)
            && fix.attribute(QGeoPositionInfo::HorizontalAccuracy) <= 50) {
            send(fix, QStringLiteral("G"));
        }
        m_last = fix;
    });
    QTimer::singleShot(20000, this, [this] {
        if (m_last.isValid()) {
            send(m_last, m_last.attribute(QGeoPositionInfo::HorizontalAccuracy) <= 100 ? QStringLiteral("G")
                                                                                      : QStringLiteral("W"));
        }
        if (m_source) {
            m_source->stopUpdates();
        }
    });
    m_source->startUpdates();
}

static QString modemProperty(const QString &path, const QString &iface, const QString &name)
{
    QDBusInterface i(Modem::Service, path, iface, QDBusConnection::systemBus());
    return i.property(name.toLatin1()).toString();
}

// TS 103 625 section 7.5.2: A"ML=1;lt=..;lg=..;rd=..;top=..;lc=..;pm=..;
// si=..;ei=..;mcc=..;mnc=..;ml=.. with ml the whole message's length.
void EmergencyLocation::send(const QGeoPositionInfo &fix, const QString &method)
{
    if (m_sent || m_number.isEmpty() || !m_modem->present()) {
        return;
    }
    m_sent = true;
    if (m_source) {
        m_source->stopUpdates();
    }
    const QString path = m_modem->path();
    const QString sim = QDBusInterface(Modem::Service, path, Modem::ModemIface, QDBusConnection::systemBus())
                            .property("Sim").value<QDBusObjectPath>().path();
    const QString imsi = sim.isEmpty() ? QString() : modemProperty(sim, "org.freedesktop.ModemManager1.Sim", "Imsi");
    const QString imei = modemProperty(path, Modem::Modem3gppIface, "Imei");
    const QString op = modemProperty(path, Modem::Modem3gppIface, "OperatorCode");
    const double radius = fix.hasAttribute(QGeoPositionInfo::HorizontalAccuracy)
        ? fix.attribute(QGeoPositionInfo::HorizontalAccuracy) : 100;
    const auto coord = [](double v, int width) {
        return (v < 0 ? QStringLiteral("-") : QStringLiteral("+"))
            + QString::number(qAbs(v), 'f', 5).rightJustified(width + 6, QLatin1Char('0'));
    };
    QString body = QStringLiteral("A\"ML=1;lt=%1;lg=%2;rd=%3;top=%4;lc=68;pm=%5;si=%6;ei=%7;mcc=%8;mnc=%9;ml=")
                       .arg(coord(fix.coordinate().latitude(), 2), coord(fix.coordinate().longitude(), 3))
                       .arg(qRound(radius))
                       .arg(fix.timestamp().toUTC().toString("yyyyMMddHHmmss"), method, imsi, imei,
                            op.left(3), op.mid(3));
    // ml counts itself: its digits are part of the length.
    int length = int(body.size()) + 1;
    for (int digits = 1; digits <= 4; ++digits) {
        if (QString::number(int(body.size()) + digits).size() == digits) {
            length = int(body.size()) + digits;
            break;
        }
    }
    body += QString::number(length);

    auto bus = QDBusConnection::systemBus();
    QDBusMessage create = QDBusMessage::createMethodCall(Modem::Service, path, Modem::MessagingIface, "Create");
    create << QVariantMap{{"number", m_number}, {"text", body}};
    const QDBusReply<QDBusObjectPath> sms = bus.call(create, QDBus::Block, 10000);
    if (!sms.isValid()) {
        qWarning("wild-phone: emergency location text could not be made");
        return;
    }
    bus.asyncCall(QDBusMessage::createMethodCall(Modem::Service, sms.value().path(),
                                                 "org.freedesktop.ModemManager1.Sms", "Send"));
    qInfo("wild-phone: emergency location sent to %s", qPrintable(m_number));
}
