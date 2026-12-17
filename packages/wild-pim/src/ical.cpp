#include "ical.h"

#include <QDateTime>
#include <QHash>
#include <QSet>
#include <QTimeZone>
#include <QUuid>

#include <libical/ical.h>

#include <climits>

namespace ical
{

namespace
{

// Owns one parsed component tree.
struct Tree {
    icalcomponent *root = nullptr;
    explicit Tree(icalcomponent *c) : root(c) {}
    Tree(const Tree &) = delete;
    ~Tree()
    {
        if (root) {
            icalcomponent_free(root);
        }
    }
};

QString text(const char *s)
{
    return s ? QString::fromUtf8(s) : QString();
}

QString systemZone()
{
    return QString::fromUtf8(QTimeZone::systemTimeZoneId());
}

bool floating(const icaltimetype &t)
{
    return !t.is_date && !icaltime_is_utc(t) && !t.zone;
}

// Dates and floating times mean the same wall clock wherever the phone is.
qint64 wallToMs(const icaltimetype &t)
{
    const QDate d(t.year, t.month, t.day);
    const QTime tm = t.is_date ? QTime(0, 0) : QTime(t.hour, t.minute, t.second);
    return QDateTime(d, tm).toMSecsSinceEpoch();
}

qint64 toMs(const icaltimetype &t)
{
    if (icaltime_is_null_time(t)) {
        return 0;
    }
    if (t.is_date || floating(t)) {
        return wallToMs(t);
    }
    return qint64(icaltime_as_timet_with_zone(t, t.zone ? t.zone : icaltimezone_get_utc_timezone())) * 1000;
}

// libical reports dates and floating times as if they were UTC.
qint64 spanToMs(time_t t, bool wall)
{
    if (!wall) {
        return qint64(t) * 1000;
    }
    const QDateTime utc = QDateTime::fromSecsSinceEpoch(t, QTimeZone::UTC);
    return QDateTime(utc.date(), utc.time()).toMSecsSinceEpoch();
}

icaltimezone *zoneFor(const QString &id)
{
    if (id.isEmpty() || id == u"UTC") {
        return icaltimezone_get_utc_timezone();
    }
    icaltimezone *z = icaltimezone_get_builtin_timezone(id.toUtf8().constData());
    return z ? z : icaltimezone_get_utc_timezone();
}

icaltimetype fromMs(qint64 ms, bool allDay, icaltimezone *zone)
{
    if (allDay) {
        const QDate d = QDateTime::fromMSecsSinceEpoch(ms).date();
        icaltimetype t = icaltime_null_date();
        t.year = d.year();
        t.month = d.month();
        t.day = d.day();
        t.is_date = 1;
        return t;
    }
    if (!zone || zone == icaltimezone_get_utc_timezone()) {
        return icaltime_from_timet_with_zone(time_t(ms / 1000), 0, icaltimezone_get_utc_timezone());
    }
    // The wall clock in that zone, written with a TZID parameter; libical
    // would otherwise mark the value as UTC.
    const QByteArray id = QByteArray(icaltimezone_get_location(zone));
    const QDateTime local = QDateTime::fromMSecsSinceEpoch(ms, QTimeZone(id));
    icaltimetype t = icaltime_null_time();
    t.year = local.date().year();
    t.month = local.date().month();
    t.day = local.date().day();
    t.hour = local.time().hour();
    t.minute = local.time().minute();
    t.second = local.time().second();
    return t;
}

// A zone's id as people know it ("Europe/London"), whatever prefix the
// VTIMEZONE's TZID carries.
QString zoneName(const icaltimetype &t)
{
    if (t.is_date || floating(t)) {
        return {};
    }
    if (icaltime_is_utc(t) || t.zone == icaltimezone_get_utc_timezone()) {
        return QStringLiteral("UTC");
    }
    QString loc = text(icaltimezone_get_location(const_cast<icaltimezone *>(t.zone)));
    if (loc.isEmpty()) {
        loc = text(icaltimezone_get_tzid(const_cast<icaltimezone *>(t.zone)));
    }
    const int slash = loc.indexOf(QLatin1String("sourceforge.net/"));
    if (slash >= 0) {
        loc = loc.mid(slash + 16);
    }
    return loc;
}

icalcomponent *masterOf(icalcomponent *cal)
{
    icalcomponent *first = nullptr;
    for (icalcomponent *c = icalcomponent_get_first_component(cal, ICAL_VEVENT_COMPONENT); c;
         c = icalcomponent_get_next_component(cal, ICAL_VEVENT_COMPONENT)) {
        if (!first) {
            first = c;
        }
        if (!icalcomponent_get_first_property(c, ICAL_RECURRENCEID_PROPERTY)) {
            return c;
        }
    }
    return first;
}

QList<icalcomponent *> eventsOf(icalcomponent *cal)
{
    QList<icalcomponent *> out;
    for (icalcomponent *c = icalcomponent_get_first_component(cal, ICAL_VEVENT_COMPONENT); c;
         c = icalcomponent_get_next_component(cal, ICAL_VEVENT_COMPONENT)) {
        out << c;
    }
    return out;
}

icalcomponent *parse(const QString &object)
{
    icalcomponent *c = icalparser_parse_string(object.toUtf8().constData());
    if (c && icalcomponent_isa(c) == ICAL_VEVENT_COMPONENT) {
        icalcomponent *cal = icalcomponent_new(ICAL_VCALENDAR_COMPONENT);
        icalcomponent_add_component(cal, c);
        return cal;
    }
    return c;
}

QString serialise(icalcomponent *cal)
{
    char *s = icalcomponent_as_ical_string_r(cal);
    const QString out = QString::fromUtf8(s);
    free(s);
    return out;
}

// libical resolves TZID for DTSTART and DTEND but not for RECURRENCE-ID.
icaltimetype recurrenceId(icalcomponent *ev)
{
    icalproperty *p = icalcomponent_get_first_property(ev, ICAL_RECURRENCEID_PROPERTY);
    if (!p) {
        return icaltime_null_time();
    }
    icaltimetype t = icalproperty_get_recurrenceid(p);
    icalparameter *tzid = icalproperty_get_first_parameter(p, ICAL_TZID_PARAMETER);
    if (t.is_date || icaltime_is_utc(t) || !tzid) {
        return t;
    }
    const char *id = icalparameter_get_tzid(tzid);
    icaltimezone *zone = icalcomponent_get_parent(ev) ? icalcomponent_get_timezone(icalcomponent_get_parent(ev), id) : nullptr;
    if (!zone) {
        zone = icaltimezone_get_builtin_timezone_from_tzid(id);
    }
    if (!zone) {
        zone = icaltimezone_get_builtin_timezone(id);
    }
    if (zone) {
        t = icaltime_set_timezone(&t, zone);
    }
    return t;
}

QString tzidOf(icalcomponent *zone)
{
    icalproperty *p = icalcomponent_get_first_property(zone, ICAL_TZID_PROPERTY);
    return p ? text(icalproperty_get_tzid(p)) : QString();
}

void removeAll(icalcomponent *c, icalproperty_kind kind)
{
    while (icalproperty *p = icalcomponent_get_first_property(c, kind)) {
        icalcomponent_remove_property(c, p);
        icalproperty_free(p);
    }
}

void ensureZone(icalcomponent *cal, icaltimezone *zone, const QString &name, qint64 from)
{
    if (!zone || zone == icaltimezone_get_utc_timezone()) {
        return;
    }
    for (icalcomponent *c = icalcomponent_get_first_component(cal, ICAL_VTIMEZONE_COMPONENT); c;
         c = icalcomponent_get_next_component(cal, ICAL_VTIMEZONE_COMPONENT)) {
        if (tzidOf(c) == name) {
            return;
        }
    }
    icalcomponent *tz = icalcomponent_new_clone(icaltimezone_get_component(zone));
    removeAll(tz, ICAL_TZID_PROPERTY);
    icalcomponent_add_property(tz, icalproperty_new_tzid(name.toUtf8().constData()));
    // The system zone files go back to the 1800s; a year before the event
    // is all anyone reading it needs, and keeps each event a few hundred
    // bytes rather than tens of kilobytes.
    const icaltimetype since = icaltime_from_timet_with_zone(time_t(from / 1000 - 366 * 24 * 3600), 0, icaltimezone_get_utc_timezone());
    icaltimezone_truncate_vtimezone(tz, since, icaltime_null_time(), 0);
    icalcomponent_add_component(cal, tz);
}

icalproperty *timeProperty(bool start, const icaltimetype &t, const QString &zone)
{
    icalproperty *p = start ? icalproperty_new_dtstart(t) : icalproperty_new_dtend(t);
    if (!t.is_date && !zone.isEmpty() && zone != u"UTC") {
        icalproperty_add_parameter(p, icalparameter_new_tzid(zone.toUtf8().constData()));
    }
    return p;
}

QList<qint64> alarmsFor(icalcomponent *ev, qint64 start, qint64 end)
{
    QList<qint64> out;
    for (icalcomponent *a = icalcomponent_get_first_component(ev, ICAL_VALARM_COMPONENT); a;
         a = icalcomponent_get_next_component(ev, ICAL_VALARM_COMPONENT)) {
        icalproperty *action = icalcomponent_get_first_property(a, ICAL_ACTION_PROPERTY);
        if (action && icalproperty_get_action(action) == ICAL_ACTION_EMAIL) {
            continue;
        }
        icalproperty *trig = icalcomponent_get_first_property(a, ICAL_TRIGGER_PROPERTY);
        if (!trig) {
            continue;
        }
        const icaltriggertype t = icalproperty_get_trigger(trig);
        if (!icaltime_is_null_time(t.time)) {
            out << toMs(t.time);
            continue;
        }
        icalparameter *rel = icalproperty_get_first_parameter(trig, ICAL_RELATED_PARAMETER);
        const bool fromEnd = rel && icalparameter_get_related(rel) == ICAL_RELATED_END;
        out << (fromEnd ? end : start) + qint64(icaldurationtype_as_int(t.duration)) * 1000;
    }
    return out;
}

struct Range {
    qint64 start = 0, end = 0;
    bool allDay = false;
    bool wall = false;
};

Range rangeOf(icalcomponent *ev)
{
    Range r;
    const icaltimetype s = icalcomponent_get_dtstart(ev);
    icaltimetype e = icalcomponent_get_dtend(ev);
    r.allDay = s.is_date;
    r.wall = s.is_date || floating(s);
    r.start = toMs(s);
    if (icaltime_is_null_time(e)) {
        r.end = r.allDay ? QDateTime::fromMSecsSinceEpoch(r.start).addDays(1).toMSecsSinceEpoch() : r.start;
    } else {
        r.end = toMs(e);
    }
    if (r.end < r.start) {
        r.end = r.start;
    }
    return r;
}

QString repeatName(const QString &rrule)
{
    if (rrule.isEmpty()) return QStringLiteral("none");
    const QStringList parts = rrule.toUpper().split(u';', Qt::SkipEmptyParts);
    QHash<QString, QString> m;
    for (const QString &p : parts) {
        m.insert(p.section(u'=', 0, 0), p.section(u'=', 1));
    }
    if (m.contains("COUNT") || m.contains("UNTIL") || m.value("INTERVAL", "1") != u"1") {
        return QStringLiteral("custom");
    }
    const QString f = m.value("FREQ");
    const QString byday = m.value("BYDAY");
    if (f == u"DAILY" && m.size() == 1) return QStringLiteral("daily");
    if (f == u"WEEKLY" && byday == u"MO,TU,WE,TH,FR") return QStringLiteral("weekdays");
    if (f == u"WEEKLY" && (m.size() == 1 || (m.size() == 2 && byday.size() == 2))) return QStringLiteral("weekly");
    if (f == u"MONTHLY" && m.size() == 1) return QStringLiteral("monthly");
    if (f == u"YEARLY" && m.size() == 1) return QStringLiteral("yearly");
    return QStringLiteral("custom");
}

QString mailOf(const char *v)
{
    QString s = text(v);
    if (s.startsWith(QLatin1String("mailto:"), Qt::CaseInsensitive)) {
        s = s.mid(7);
    }
    return s;
}

} // namespace

QString newUid()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QList<Object> split(const QString &textIn, QString *method)
{
    QList<Object> out;
    Tree tree(icalparser_parse_string(textIn.toUtf8().constData()));
    if (!tree.root) {
        return out;
    }
    QList<icalcomponent *> cals;
    if (icalcomponent_isa(tree.root) == ICAL_VCALENDAR_COMPONENT) {
        cals << tree.root;
    } else if (icalcomponent_isa(tree.root) == ICAL_VEVENT_COMPONENT) {
        icalcomponent *cal = icalcomponent_new(ICAL_VCALENDAR_COMPONENT);
        icalcomponent_add_component(cal, icalcomponent_new_clone(tree.root));
        icalcomponent_free(tree.root);
        tree.root = cal;
        cals << cal;
    } else {
        for (icalcomponent *c = icalcomponent_get_first_component(tree.root, ICAL_VCALENDAR_COMPONENT); c;
             c = icalcomponent_get_next_component(tree.root, ICAL_VCALENDAR_COMPONENT)) {
            cals << c;
        }
    }
    QStringList order;
    QHash<QString, icalcomponent *> objects;
    for (icalcomponent *cal : std::as_const(cals)) {
        if (method && icalcomponent_get_first_property(cal, ICAL_METHOD_PROPERTY)) {
            *method = text(icalproperty_method_to_string(icalcomponent_get_method(cal)));
        }
        for (icalcomponent *ev : eventsOf(cal)) {
            QString uid = text(icalcomponent_get_uid(ev));
            if (uid.isEmpty()) {
                uid = newUid();
                icalcomponent_set_uid(ev, uid.toUtf8().constData());
            }
            icalcomponent *obj = objects.value(uid);
            if (!obj) {
                obj = icalcomponent_new(ICAL_VCALENDAR_COMPONENT);
                icalcomponent_add_property(obj, icalproperty_new_version("2.0"));
                icalcomponent_add_property(obj, icalproperty_new_prodid("-//Wild OS//Calendar//EN"));
                for (icalcomponent *tz = icalcomponent_get_first_component(cal, ICAL_VTIMEZONE_COMPONENT); tz;
                     tz = icalcomponent_get_next_component(cal, ICAL_VTIMEZONE_COMPONENT)) {
                    icalcomponent_add_component(obj, icalcomponent_new_clone(tz));
                }
                objects.insert(uid, obj);
                order << uid;
            }
            icalcomponent_add_component(obj, icalcomponent_new_clone(ev));
        }
    }
    for (const QString &uid : std::as_const(order)) {
        icalcomponent *obj = objects.value(uid);
        out << Object{uid, serialise(obj)};
        icalcomponent_free(obj);
    }
    return out;
}

QVariantMap read(const QString &object)
{
    QVariantMap m;
    Tree tree(parse(object));
    icalcomponent *ev = tree.root ? masterOf(tree.root) : nullptr;
    if (!ev) {
        return m;
    }
    const Range r = rangeOf(ev);
    m["uid"] = text(icalcomponent_get_uid(ev));
    m["title"] = text(icalcomponent_get_summary(ev));
    m["location"] = text(icalcomponent_get_location(ev));
    m["description"] = text(icalcomponent_get_description(ev));
    m["start"] = r.start;
    m["end"] = r.end;
    m["allDay"] = r.allDay;
    m["timeZone"] = zoneName(icalcomponent_get_dtstart(ev));
    QString rrule;
    if (icalproperty *p = icalcomponent_get_first_property(ev, ICAL_RRULE_PROPERTY)) {
        icalrecurrencetype rt = icalproperty_get_rrule(p);
        rrule = text(icalrecurrencetype_as_string(&rt));
    }
    m["rrule"] = rrule;
    m["repeat"] = repeatName(rrule);
    QVariantList reminders;
    for (const qint64 at : alarmsFor(ev, r.start, r.end)) {
        reminders << int((r.start - at) / 60000);
    }
    m["reminders"] = reminders;
    if (icalproperty *o = icalcomponent_get_first_property(ev, ICAL_ORGANIZER_PROPERTY)) {
        icalparameter *cn = icalproperty_get_first_parameter(o, ICAL_CN_PARAMETER);
        m["organizer"] = QVariantMap{{"name", cn ? text(icalparameter_get_cn(cn)) : QString()},
                                     {"email", mailOf(icalproperty_get_organizer(o))}};
    }
    QVariantList attendees;
    for (icalproperty *a = icalcomponent_get_first_property(ev, ICAL_ATTENDEE_PROPERTY); a;
         a = icalcomponent_get_next_property(ev, ICAL_ATTENDEE_PROPERTY)) {
        icalparameter *cn = icalproperty_get_first_parameter(a, ICAL_CN_PARAMETER);
        icalparameter *ps = icalproperty_get_first_parameter(a, ICAL_PARTSTAT_PARAMETER);
        QString status = QStringLiteral("needs-action");
        if (ps) {
            switch (icalparameter_get_partstat(ps)) {
            case ICAL_PARTSTAT_ACCEPTED: status = QStringLiteral("accepted"); break;
            case ICAL_PARTSTAT_DECLINED: status = QStringLiteral("declined"); break;
            case ICAL_PARTSTAT_TENTATIVE: status = QStringLiteral("tentative"); break;
            default: break;
            }
        }
        attendees << QVariantMap{{"name", cn ? text(icalparameter_get_cn(cn)) : QString()},
                                 {"email", mailOf(icalproperty_get_attendee(a))},
                                 {"status", status}};
    }
    m["attendees"] = attendees;
    switch (icalcomponent_get_status(ev)) {
    case ICAL_STATUS_CANCELLED: m["status"] = QStringLiteral("cancelled"); break;
    case ICAL_STATUS_TENTATIVE: m["status"] = QStringLiteral("tentative"); break;
    default: m["status"] = QStringLiteral("confirmed"); break;
    }
    if (icalproperty *u = icalcomponent_get_first_property(ev, ICAL_URL_PROPERTY)) {
        m["url"] = text(icalproperty_get_url(u));
    }
    return m;
}

QString write(const QString &object, const QVariantMap &e)
{
    Tree tree(object.isEmpty() ? nullptr : parse(object));
    if (!tree.root) {
        tree.root = icalcomponent_new(ICAL_VCALENDAR_COMPONENT);
        icalcomponent_add_property(tree.root, icalproperty_new_version("2.0"));
        icalcomponent_add_property(tree.root, icalproperty_new_prodid("-//Wild OS//Calendar//EN"));
    }
    icalcomponent *ev = masterOf(tree.root);
    if (!ev) {
        ev = icalcomponent_new(ICAL_VEVENT_COMPONENT);
        const QString uid = e.value("uid").toString().isEmpty() ? newUid() : e.value("uid").toString();
        icalcomponent_set_uid(ev, uid.toUtf8().constData());
        icalcomponent_add_property(ev, icalproperty_new_created(icaltime_current_time_with_zone(icaltimezone_get_utc_timezone())));
        icalcomponent_add_component(tree.root, ev);
    }
    auto setText = [ev](const char *key, const QVariantMap &e, icalproperty_kind kind,
                        icalproperty *(*make)(const char *)) {
        if (!e.contains(QLatin1String(key))) {
            return;
        }
        removeAll(ev, kind);
        const QString v = e.value(QLatin1String(key)).toString();
        if (!v.isEmpty()) {
            icalcomponent_add_property(ev, make(v.toUtf8().constData()));
        }
    };
    setText("title", e, ICAL_SUMMARY_PROPERTY, icalproperty_new_summary);
    setText("location", e, ICAL_LOCATION_PROPERTY, icalproperty_new_location);
    setText("description", e, ICAL_DESCRIPTION_PROPERTY, icalproperty_new_description);
    setText("url", e, ICAL_URL_PROPERTY, icalproperty_new_url);

    if (e.contains("start")) {
        const bool allDay = e.value("allDay").toBool();
        QString zone = e.value("timeZone").toString();
        if (zone.isEmpty()) {
            zone = systemZone();
        }
        icaltimezone *tz = allDay ? nullptr : zoneFor(zone);
        if (tz == icaltimezone_get_utc_timezone()) {
            zone = QStringLiteral("UTC");
        }
        const qint64 start = e.value("start").toLongLong();
        qint64 end = e.value("end", start).toLongLong();
        if (allDay && end <= start) {
            end = QDateTime::fromMSecsSinceEpoch(start).addDays(1).toMSecsSinceEpoch();
        }
        removeAll(ev, ICAL_DTSTART_PROPERTY);
        removeAll(ev, ICAL_DTEND_PROPERTY);
        removeAll(ev, ICAL_DURATION_PROPERTY);
        icalcomponent_add_property(ev, timeProperty(true, fromMs(start, allDay, tz), zone));
        icalcomponent_add_property(ev, timeProperty(false, fromMs(end, allDay, tz), zone));
        if (!allDay) {
            ensureZone(tree.root, tz, zone, start);
        }
    }
    if (e.contains("rrule")) {
        removeAll(ev, ICAL_RRULE_PROPERTY);
        const QString rule = e.value("rrule").toString();
        if (!rule.isEmpty()) {
            const icalrecurrencetype rt = icalrecurrencetype_from_string(rule.toUtf8().constData());
            if (rt.freq != ICAL_NO_RECURRENCE) {
                icalcomponent_add_property(ev, icalproperty_new_rrule(rt));
            }
        }
    }
    if (e.contains("reminders")) {
        QList<icalcomponent *> drop;
        for (icalcomponent *a = icalcomponent_get_first_component(ev, ICAL_VALARM_COMPONENT); a;
             a = icalcomponent_get_next_component(ev, ICAL_VALARM_COMPONENT)) {
            icalproperty *action = icalcomponent_get_first_property(a, ICAL_ACTION_PROPERTY);
            if (!action || icalproperty_get_action(action) != ICAL_ACTION_EMAIL) {
                drop << a;
            }
        }
        for (icalcomponent *a : drop) {
            icalcomponent_remove_component(ev, a);
            icalcomponent_free(a);
        }
        const QString summary = text(icalcomponent_get_summary(ev));
        for (const QVariant &v : e.value("reminders").toList()) {
            icalcomponent *a = icalcomponent_new(ICAL_VALARM_COMPONENT);
            icalcomponent_add_property(a, icalproperty_new_action(ICAL_ACTION_DISPLAY));
            icalcomponent_add_property(a, icalproperty_new_description(summary.isEmpty() ? "Reminder" : summary.toUtf8().constData()));
            icaltriggertype t{};
            t.time = icaltime_null_time();
            t.duration = icaldurationtype_from_int(-v.toInt() * 60);
            icalcomponent_add_property(a, icalproperty_new_trigger(t));
            icalcomponent_add_component(ev, a);
        }
    }
    if (e.contains("status")) {
        const QString s = e.value("status").toString();
        icalcomponent_set_status(ev, s == u"cancelled" ? ICAL_STATUS_CANCELLED
                                     : s == u"tentative" ? ICAL_STATUS_TENTATIVE : ICAL_STATUS_CONFIRMED);
    }
    const icaltimetype now = icaltime_current_time_with_zone(icaltimezone_get_utc_timezone());
    removeAll(ev, ICAL_DTSTAMP_PROPERTY);
    icalcomponent_add_property(ev, icalproperty_new_dtstamp(now));
    removeAll(ev, ICAL_LASTMODIFIED_PROPERTY);
    icalcomponent_add_property(ev, icalproperty_new_lastmodified(now));
    int seq = 0;
    if (icalproperty *p = icalcomponent_get_first_property(ev, ICAL_SEQUENCE_PROPERTY)) {
        seq = icalproperty_get_sequence(p) + 1;
    }
    removeAll(ev, ICAL_SEQUENCE_PROPERTY);
    icalcomponent_add_property(ev, icalproperty_new_sequence(seq));
    return serialise(tree.root);
}

QString exclude(const QString &object, qint64 originalStart)
{
    Tree tree(parse(object));
    if (!tree.root) {
        return object;
    }
    icalcomponent *master = masterOf(tree.root);
    for (icalcomponent *ev : eventsOf(tree.root)) {
        icalproperty *rid = icalcomponent_get_first_property(ev, ICAL_RECURRENCEID_PROPERTY);
        if (rid && toMs(recurrenceId(ev)) == originalStart) {
            icalcomponent_remove_component(tree.root, ev);
            icalcomponent_free(ev);
        }
    }
    if (master) {
        const icaltimetype s = icalcomponent_get_dtstart(master);
        // In UTC for a zoned series: exact, and no TZID to resolve.
        icaltimetype ex;
        if (s.is_date) {
            ex = fromMs(originalStart, true, nullptr);
        } else if (floating(s)) {
            const QDateTime local = QDateTime::fromMSecsSinceEpoch(originalStart);
            ex = icaltime_null_time();
            ex.year = local.date().year();
            ex.month = local.date().month();
            ex.day = local.date().day();
            ex.hour = local.time().hour();
            ex.minute = local.time().minute();
            ex.second = local.time().second();
        } else {
            ex = icaltime_from_timet_with_zone(time_t(originalStart / 1000), 0, icaltimezone_get_utc_timezone());
        }
        icalproperty *p = icalproperty_new_exdate(ex);
        icalcomponent_add_property(master, p);
    }
    return serialise(tree.root);
}

namespace
{
struct ExpandState {
    qint64 duration;
    bool wall;
    bool allDay;
    QList<qint64> *starts;
};

void collect(icalcomponent *, icaltime_span *span, void *data)
{
    auto *st = static_cast<ExpandState *>(data);
    st->starts->append(spanToMs(span->start, st->wall));
}
}

QList<Occurrence> expand(const QString &object, qint64 from, qint64 to)
{
    QList<Occurrence> out;
    Tree tree(parse(object));
    if (!tree.root) {
        return out;
    }
    icalcomponent *master = masterOf(tree.root);
    if (!master) {
        return out;
    }
    QList<icalcomponent *> overrides;
    QSet<qint64> overridden;
    for (icalcomponent *ev : eventsOf(tree.root)) {
        if (ev != master && icalcomponent_get_first_property(ev, ICAL_RECURRENCEID_PROPERTY)) {
            overrides << ev;
            overridden.insert(toMs(recurrenceId(ev)));
        }
    }
    const Range r = rangeOf(master);
    const bool recurring = icalcomponent_get_first_property(master, ICAL_RRULE_PROPERTY)
                           || icalcomponent_get_first_property(master, ICAL_RDATE_PROPERTY);
    const QString title = text(icalcomponent_get_summary(master));
    const QString location = text(icalcomponent_get_location(master));
    const QString uid = text(icalcomponent_get_uid(master));

    auto make = [&](icalcomponent *ev, qint64 start, qint64 end, qint64 original, bool allDay) {
        if (icalcomponent_get_status(ev) == ICAL_STATUS_CANCELLED && ev != master) {
            return;
        }
        if (!(start < to && (end > from || (end == start && start >= from)))) {
            return;
        }
        Occurrence o;
        o.uid = uid;
        o.start = start;
        o.end = end;
        o.original = original;
        o.allDay = allDay;
        o.recurring = recurring;
        o.title = ev == master ? title : text(icalcomponent_get_summary(ev));
        o.location = ev == master ? location : text(icalcomponent_get_location(ev));
        o.alarms = alarmsFor(ev, start, end);
        out << o;
    };

    if (!recurring) {
        make(master, r.start, r.end, r.start, r.allDay);
    } else {
        QList<qint64> starts;
        ExpandState st{r.end - r.start, r.wall, r.allDay, &starts};
        // Widen the window by the event's length so an occurrence that
        // started before it and is still going is found.
        const qint64 lookBack = qMax<qint64>(r.end - r.start, 0) + 24 * 3600 * 1000LL;
        const icaltimetype ws = icaltime_from_timet_with_zone(time_t((from - lookBack) / 1000), 0, icaltimezone_get_utc_timezone());
        const icaltimetype we = icaltime_from_timet_with_zone(time_t(to / 1000), 0, icaltimezone_get_utc_timezone());
        icalcomponent_foreach_recurrence(master, ws, we, collect, &st);
        for (const qint64 s : std::as_const(starts)) {
            if (overridden.contains(s)) {
                continue;
            }
            qint64 e = s + (r.end - r.start);
            if (r.allDay) {
                const int days = int(QDateTime::fromMSecsSinceEpoch(r.start).date().daysTo(QDateTime::fromMSecsSinceEpoch(r.end).date()));
                e = QDateTime(QDateTime::fromMSecsSinceEpoch(s).date().addDays(qMax(days, 1)), QTime(0, 0)).toMSecsSinceEpoch();
            }
            make(master, s, e, s, r.allDay);
        }
    }
    for (icalcomponent *ev : std::as_const(overrides)) {
        const Range orr = rangeOf(ev);
        make(ev, orr.start, orr.end, toMs(recurrenceId(ev)), orr.allDay);
    }
    std::sort(out.begin(), out.end(), [](const Occurrence &a, const Occurrence &b) { return a.start < b.start; });
    return out;
}

void bounds(const QString &object, qint64 *start, qint64 *end, qint64 *lastEnd, bool *recurring)
{
    *start = *end = *lastEnd = 0;
    *recurring = false;
    Tree tree(parse(object));
    icalcomponent *master = tree.root ? masterOf(tree.root) : nullptr;
    if (!master) {
        return;
    }
    const Range r = rangeOf(master);
    *start = r.start;
    *end = r.end;
    *lastEnd = r.end;
    icalproperty *rr = icalcomponent_get_first_property(master, ICAL_RRULE_PROPERTY);
    *recurring = rr || icalcomponent_get_first_property(master, ICAL_RDATE_PROPERTY);
    if (rr) {
        const icalrecurrencetype rt = icalproperty_get_rrule(rr);
        if (!icaltime_is_null_time(rt.until)) {
            *lastEnd = toMs(rt.until) + (r.end - r.start) + 24 * 3600 * 1000LL;
        } else {
            *lastEnd = LLONG_MAX;
        }
    } else if (*recurring) {
        *lastEnd = LLONG_MAX;
    }
    // Changed occurrences may have moved later than the series.
    for (icalcomponent *ev : eventsOf(tree.root)) {
        if (ev != master) {
            *lastEnd = qMax(*lastEnd, rangeOf(ev).end);
        }
    }
}

QString join(const QStringList &objects)
{
    icalcomponent *cal = icalcomponent_new(ICAL_VCALENDAR_COMPONENT);
    icalcomponent_add_property(cal, icalproperty_new_version("2.0"));
    icalcomponent_add_property(cal, icalproperty_new_prodid("-//Wild OS//Calendar//EN"));
    QSet<QString> zones;
    QList<icalcomponent *> events;
    for (const QString &o : objects) {
        Tree tree(parse(o));
        if (!tree.root) {
            continue;
        }
        for (icalcomponent *tz = icalcomponent_get_first_component(tree.root, ICAL_VTIMEZONE_COMPONENT); tz;
             tz = icalcomponent_get_next_component(tree.root, ICAL_VTIMEZONE_COMPONENT)) {
            const QString id = tzidOf(tz);
            if (!zones.contains(id)) {
                zones.insert(id);
                icalcomponent_add_component(cal, icalcomponent_new_clone(tz));
            }
        }
        for (icalcomponent *ev : eventsOf(tree.root)) {
            events << icalcomponent_new_clone(ev);
        }
    }
    for (icalcomponent *ev : std::as_const(events)) {
        icalcomponent_add_component(cal, ev);
    }
    const QString out = serialise(cal);
    icalcomponent_free(cal);
    return out;
}

}
