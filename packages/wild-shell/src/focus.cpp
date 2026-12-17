#include "focus.h"

#include "notifications.h"

#include <QDateTime>
#include <QSettings>

static FocusMode *s_instance = nullptr;

FocusMode::FocusMode(NotificationModel *notifications, QObject *parent)
    : QObject(parent)
    , m_notifications(notifications)
{
    s_instance = this;
    // Once a minute is as fine as the schedule goes, and picks up a change
    // made in Settings.
    m_tick.setInterval(30000);
    connect(&m_tick, &QTimer::timeout, this, &FocusMode::reload);
    m_tick.start();
    reload();
}

FocusMode *FocusMode::instance()
{
    return s_instance;
}

static int minutesOf(const QString &hhmm, int fallback)
{
    QTime t = QTime::fromString(hhmm, "HH:mm");
    if (!t.isValid()) {
        t = QTime::fromString(hhmm, "H:mm");
    }
    return t.isValid() ? t.hour() * 60 + t.minute() : fallback;
}

void FocusMode::reload()
{
    QSettings s(QStringLiteral("wildos"), QStringLiteral("shell"));
    m_apps = s.value("focus/apps").toStringList();
    bool on = s.value("focus/on", false).toBool();
    const QString schedule = s.value("focus/schedule", "none").toString();
    const QDateTime now = QDateTime::currentDateTime();
    const int minute = now.time().hour() * 60 + now.time().minute();
    if (schedule == u"weekdays") {
        on = on || (now.date().dayOfWeek() <= 5 && minute >= 9 * 60 && minute < 17 * 60);
    } else if (schedule == u"custom") {
        // The hours are picked with Settings' time picker, which keeps
        // them in style.conf.
        QSettings style(QStringLiteral("wildos"), QStringLiteral("style"));
        const int from = minutesOf(style.value("focus/from", "09:00").toString(), 9 * 60);
        const int to = minutesOf(style.value("focus/to", "17:00").toString(), 17 * 60);
        // Hours that pass midnight wrap round.
        on = on || (from <= to ? (minute >= from && minute < to) : (minute >= from || minute < to));
    }
    if (on != m_active) {
        m_active = on;
        emit changed();
    }
}

bool FocusMode::paused(const QString &app) const
{
    return m_active && !app.isEmpty() && m_apps.contains(app);
}

void FocusMode::tellPaused(const QString &app, const QString &name)
{
    Q_UNUSED(app);
    m_notifications->Notify(tr("Focus"), 0, QStringLiteral("qrc:/qt/qml/WildShell/assets/icons/settings.svg"),
                            tr("%1 is paused").arg(name),
                            tr("Focus has it paused. Turn Focus off in Settings to use it."), {}, {}, 5000);
}
