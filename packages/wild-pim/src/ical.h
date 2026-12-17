// iCalendar (RFC 5545) through libical: one event is kept as the whole
// VCALENDAR object it came in (the series, its changed occurrences and the
// time zones they use), exactly as CalDAV stores it, and only the
// properties the Calendar app edits are ever rewritten.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace ical
{

struct Object {
    QString uid;
    QString text;   // a VCALENDAR with every component of that UID
};

struct Occurrence {
    QString uid;
    qint64 start = 0;      // ms since the epoch
    qint64 end = 0;
    qint64 original = 0;   // the series' own start for this occurrence
    bool allDay = false;
    bool recurring = false;
    QString title;
    QString location;
    QList<qint64> alarms;  // when each reminder is due, ms since the epoch
};

// The events in an .ics file, one object per UID. method is the file's
// METHOD (REQUEST for an invitation), if any.
QList<Object> split(const QString &text, QString *method = nullptr);

// The series' own fields: uid, title, location, description, start, end
// (ms), allDay, timeZone (IANA id, empty for UTC or floating), rrule (the
// RRULE text), repeat (none, daily, weekdays, weekly, monthly, yearly or
// custom), reminders (minutes before the start), organizer, attendees
// ({name, email, status}), status, url.
QVariantMap read(const QString &object);

// Writes the fields given in event into object (a new VCALENDAR if empty),
// keeping every other property, and bumps SEQUENCE.
QString write(const QString &object, const QVariantMap &event);

// Leaves one occurrence out of a series (EXDATE), or drops a changed
// occurrence's own component.
QString exclude(const QString &object, qint64 originalStart);

// Every occurrence that overlaps [from, to).
QList<Occurrence> expand(const QString &object, qint64 from, qint64 to);

// Start, end of the first occurrence and the end of the last (INT64_MAX for
// a series without end), for finding candidates without expanding.
void bounds(const QString &object, qint64 *start, qint64 *end, qint64 *lastEnd, bool *recurring);

// One VCALENDAR holding every given object's components.
QString join(const QStringList &objects);

QString newUid();

}
