#include "usage.h"

#include "perfstate.h"
#include "power.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>

static QString usageDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/wildos/usage";
}

UsageLog::UsageLog(PerfState *perf, Power *power, QObject *parent)
    : QObject(parent)
    , m_perf(perf)
    , m_power(power)
{
    QDir().mkpath(usageDir());
    connect(perf, &PerfState::changed, this, &UsageLog::update);
    connect(power, &Power::screenOnChanged, this, &UsageLog::update);
    // A long session in one app is still counted if the phone dies.
    m_flush.setInterval(60000);
    connect(&m_flush, &QTimer::timeout, this, &UsageLog::flush);
    m_flush.start();
    update();

    const QDate oldest = QDate::currentDate().addDays(-30);
    for (const QString &f : QDir(usageDir()).entryList({"????-??-??.ini"}, QDir::Files)) {
        const QDate d = QDate::fromString(f.left(10), Qt::ISODate);
        if (d.isValid() && d < oldest) {
            QFile::remove(usageDir() + "/" + f);
        }
    }
}

void UsageLog::update()
{
    const QString app = m_power->screenOn() ? m_perf->foreground() : QString();
    if (app == m_app) {
        return;
    }
    flush();
    m_app = app;
    m_since = QDateTime::currentDateTime();
    if (!app.isEmpty()) {
        QSettings last(usageDir() + "/last-used.ini", QSettings::IniFormat);
        last.setValue("apps/" + app, m_since.toString(Qt::ISODate));
    }
}

// Adds the time since the last flush to today's file; a span over midnight
// all goes to the new day, which is close enough for minutes a day.
void UsageLog::flush()
{
    const QDateTime now = QDateTime::currentDateTime();
    if (!m_app.isEmpty() && m_since.isValid()) {
        const qint64 secs = m_since.secsTo(now);
        if (secs > 0 && secs < 24 * 3600) {
            QSettings day(usageDir() + "/" + now.date().toString(Qt::ISODate) + ".ini", QSettings::IniFormat);
            const QString key = "apps/" + m_app;
            day.setValue(key, day.value(key, 0).toLongLong() + secs);
        }
    }
    m_since = now;
}
