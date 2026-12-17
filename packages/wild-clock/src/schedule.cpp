#include "schedule.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

namespace Schedule {

QString path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/wildos/alarms.json";
}

QJsonObject load()
{
    QFile f(path());
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(f.readAll()).object();
}

void save(const QJsonObject &all)
{
    QDir().mkpath(QFileInfo(path()).absolutePath());
    // Written whole and renamed over the old file, so wild-alarmd never
    // reads half of it.
    QSaveFile f(path());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(all).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

QDateTime nextFor(const QJsonObject &alarm, const QDateTime &now)
{
    if (!alarm.value("on").toBool()) {
        return {};
    }
    const QTime at(alarm.value("hour").toInt(), alarm.value("minute").toInt());
    const QJsonArray days = alarm.value("days").toArray();
    for (int i = 0; i < 8; ++i) {
        const QDate d = now.date().addDays(i);
        const QDateTime t(d, at);
        if (t <= now) {
            continue;
        }
        if (days.isEmpty() || days.contains(d.dayOfWeek())) {
            return t;
        }
    }
    return {};
}

Next next(const QJsonObject &all, const QDateTime &now)
{
    Next n;
    auto consider = [&](const QDateTime &when, const QString &what) {
        if (when.isValid() && when > now && (!n.when.isValid() || when < n.when)) {
            n.when = when;
            n.what = what;
        }
    };
    const QJsonObject timer = all.value("timer").toObject();
    if (timer.value("end").toDouble() > 0) {
        consider(QDateTime::fromMSecsSinceEpoch(qint64(timer.value("end").toDouble())), QStringLiteral("timer"));
    }
    const QJsonObject snooze = all.value("snooze").toObject();
    if (snooze.value("until").toDouble() > 0) {
        consider(QDateTime::fromMSecsSinceEpoch(qint64(snooze.value("until").toDouble())), snooze.value("id").toString());
    }
    for (const QJsonValue &v : all.value("alarms").toArray()) {
        const QJsonObject a = v.toObject();
        consider(nextFor(a, now), a.value("id").toString());
    }
    return n;
}

} // namespace Schedule
