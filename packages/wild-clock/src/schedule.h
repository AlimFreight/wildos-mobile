// The alarms and the running timer, kept in ~/.config/wildos/alarms.json
// and shared by the Clock app (which edits them) and wild-alarmd (which
// wakes the phone for them):
//
//   { "alarms": [ { "id", "hour", "minute", "days": [1..7, Monday = 1],
//                   "label", "on" } ],
//     "timer":  { "end": ms since 1970, "seconds": length, "label" },
//     "snooze": { "id", "until": ms since 1970 } }
//
// An alarm with no days rings once and turns itself off.
#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QString>

namespace Schedule {

QString path();
QJsonObject load();
void save(const QJsonObject &all);

// The next moment anything rings after now, and what it is ("timer", the
// snoozed alarm's id or an alarm's id). Invalid when nothing is set.
struct Next
{
    QDateTime when;
    QString what;
};
Next next(const QJsonObject &all, const QDateTime &now);

// When one alarm next rings after now.
QDateTime nextFor(const QJsonObject &alarm, const QDateTime &now);

} // namespace Schedule
