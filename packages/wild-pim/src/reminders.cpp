#include "reminders.h"

#include "db.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDateTime>
#include <QLocale>

namespace
{
const qint64 kLookBack = 60 * 60 * 1000LL;
const qint64 kHorizon = 6 * 60 * 60 * 1000LL;

QString when(const QVariantMap &r)
{
    const QDateTime start = QDateTime::fromMSecsSinceEpoch(r.value("start").toLongLong());
    const QDateTime end = QDateTime::fromMSecsSinceEpoch(r.value("end").toLongLong());
    const QDate today = QDate::currentDate();
    QString day;
    if (start.date() == today) {
        day = QObject::tr("Today");
    } else if (start.date() == today.addDays(1)) {
        day = QObject::tr("Tomorrow");
    } else {
        day = QLocale().toString(start.date(), QStringLiteral("dddd d MMMM"));
    }
    if (r.value("allDay").toBool()) {
        return day;
    }
    const QString fmt = QStringLiteral("HH:mm");
    if (end > start) {
        return QObject::tr("%1, %2 to %3").arg(day, start.toString(fmt), end.toString(fmt));
    }
    return QObject::tr("%1 at %2").arg(day, start.toString(fmt));
}
}

Reminders::Reminders(QObject *parent) : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::CoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Reminders::check);
    // Many changes arrive at once during a sync; look once they settle.
    m_settle.setSingleShot(true);
    m_settle.setInterval(500);
    connect(&m_settle, &QTimer::timeout, this, &Reminders::check);
    connect(Db::notifier(), &Notifier::eventsChanged, &m_settle, qOverload<>(&QTimer::start));
    connect(Db::notifier(), &Notifier::calendarsChanged, &m_settle, qOverload<>(&QTimer::start));
    QDBusConnection::systemBus().connect("org.freedesktop.login1", "/org/freedesktop/login1",
                                         "org.freedesktop.login1.Manager", "PrepareForSleep", this,
                                         SLOT(prepareForSleep(bool)));
    m_checkedUntil = QDateTime::currentMSecsSinceEpoch();
}

void Reminders::prepareForSleep(bool sleeping)
{
    if (!sleeping) {
        check();
    }
}

void Reminders::check()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    // From where the last look ended, but never more than an hour back:
    // a reminder for something long started is no use.
    const qint64 from = qMax(m_checkedUntil, now - kLookBack);
    for (const QVariant &v : Db::dueReminders(from, now + 1000)) {
        const QVariantMap r = v.toMap();
        if (Db::markFired(r.value("key").toString())) {
            notify(r);
        }
    }
    m_checkedUntil = now + 1000;
    qint64 next = now + kHorizon;
    const QVariantList upcoming = Db::dueReminders(now + 1000, now + kHorizon);
    if (!upcoming.isEmpty()) {
        next = upcoming.first().toMap().value("at").toLongLong();
    }
    m_timer.start(int(qBound<qint64>(1000, next - now, kHorizon)));
}

void Reminders::notify(const QVariantMap &r)
{
    QString body = when(r);
    const QString location = r.value("location").toString();
    if (!location.isEmpty()) {
        body += QStringLiteral("\n") + location;
    }
    auto msg = QDBusMessage::createMethodCall("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                                              "org.freedesktop.Notifications", "Notify");
    const QString title = r.value("title").toString().isEmpty() ? tr("Event") : r.value("title").toString();
    msg << QStringLiteral("Calendar") << uint(0) << QStringLiteral("org.wildos.Calendar") << title << body
        << QStringList{"default", tr("Open")}
        << QVariantMap{{"desktop-entry", QStringLiteral("org.wildos.Calendar")},
                       {"category", QStringLiteral("x-wildos.reminder")},
                       {"x-wildos-event", r.value("id")},
                       {"urgency", QVariant::fromValue(uchar(1))}}
        << -1;
    QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
}
