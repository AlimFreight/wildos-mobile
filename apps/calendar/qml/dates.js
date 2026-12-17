// SPDX-License-Identifier: GPL-3.0-or-later
.pragma library

// Dates as people read them, and the few calendar sums the views need.
// Times are milliseconds since the epoch, shown in the phone's time zone.

var DAY = 24 * 3600 * 1000

function startOfDay(t) {
    var d = new Date(t)
    return new Date(d.getFullYear(), d.getMonth(), d.getDate()).getTime()
}

function addDays(t, n) {
    var d = new Date(t)
    return new Date(d.getFullYear(), d.getMonth(), d.getDate() + n, d.getHours(), d.getMinutes()).getTime()
}

function addMonths(t, n) {
    var d = new Date(t)
    return new Date(d.getFullYear(), d.getMonth() + n, 1).getTime()
}

function sameDay(a, b) {
    return startOfDay(a) === startOfDay(b)
}

// The Monday (or the locale's first day) on or before t; firstDay is
// Qt.locale().firstDayOfWeek (0 Sunday to 6 Saturday, Qt's 7 is Sunday).
function startOfWeek(t, firstDay) {
    var f = firstDay % 7
    var d = new Date(startOfDay(t))
    var back = (d.getDay() - f + 7) % 7
    return addDays(d.getTime(), -back)
}

// The six weeks a month view shows.
function monthGrid(year, month, firstDay) {
    var first = new Date(year, month, 1).getTime()
    var start = startOfWeek(first, firstDay)
    var days = []
    for (var i = 0; i < 42; i++) {
        days.push(addDays(start, i))
    }
    return days
}

function pad(n) {
    return (n < 10 ? "0" : "") + n
}

function clock(t) {
    var d = new Date(t)
    return pad(d.getHours()) + ":" + pad(d.getMinutes())
}

function dayTitle(t, locale, now) {
    var today = startOfDay(now)
    var day = startOfDay(t)
    if (day === today) return qsTr("Today")
    if (day === addDays(today, 1)) return qsTr("Tomorrow")
    if (day === addDays(today, -1)) return qsTr("Yesterday")
    var d = new Date(t)
    var sameYear = d.getFullYear() === new Date(now).getFullYear()
    return locale.toString(d, sameYear ? "dddd d MMMM" : "dddd d MMMM yyyy")
}

// "10:15 to 11:00", "All day", "Until 14:00", "From 22:00".
function timeRange(o, dayStart) {
    if (o.allDay) {
        var days = Math.round((startOfDay(o.end) - startOfDay(o.start)) / DAY)
        return days > 1 ? qsTr("All day, %1 days").arg(days) : qsTr("All day")
    }
    var startsBefore = dayStart !== undefined && o.start < dayStart
    var endsAfter = dayStart !== undefined && o.end > addDays(dayStart, 1)
    if (startsBefore && endsAfter) return qsTr("All day")
    if (startsBefore) return qsTr("Until %1").arg(clock(o.end))
    if (endsAfter) return qsTr("From %1").arg(clock(o.start))
    if (o.end <= o.start) return clock(o.start)
    return qsTr("%1 to %2").arg(clock(o.start)).arg(clock(o.end))
}

var repeats = [
    { value: "none", rule: "", label: qsTr("Never") },
    { value: "daily", rule: "FREQ=DAILY", label: qsTr("Every day") },
    { value: "weekdays", rule: "FREQ=WEEKLY;BYDAY=MO,TU,WE,TH,FR", label: qsTr("Every weekday") },
    { value: "weekly", rule: "FREQ=WEEKLY", label: qsTr("Every week") },
    { value: "monthly", rule: "FREQ=MONTHLY", label: qsTr("Every month") },
    { value: "yearly", rule: "FREQ=YEARLY", label: qsTr("Every year") }
]

function repeatLabel(value) {
    for (var i = 0; i < repeats.length; i++) {
        if (repeats[i].value === value) return repeats[i].label
    }
    return qsTr("Custom repeat")
}

function repeatRule(value) {
    for (var i = 0; i < repeats.length; i++) {
        if (repeats[i].value === value) return repeats[i].rule
    }
    return ""
}

var reminders = [-1, 0, 5, 10, 15, 30, 60, 120, 1440, 2880, 10080]

function reminderLabel(m) {
    if (m < 0) return qsTr("None")
    if (m === 0) return qsTr("At the time")
    if (m < 60) return qsTr("%1 minutes before").arg(m)
    if (m === 60) return qsTr("1 hour before")
    if (m < 1440) return qsTr("%1 hours before").arg(m / 60)
    if (m === 1440) return qsTr("1 day before")
    if (m < 10080) return qsTr("%1 days before").arg(m / 1440)
    if (m === 10080) return qsTr("1 week before")
    return qsTr("%1 days before").arg(Math.round(m / 1440))
}

// Lays out overlapping timed events side by side: each gets col and cols.
function columns(items) {
    var sorted = items.slice().sort(function (a, b) { return a.start - b.start || b.end - a.end })
    var groups = [], group = [], groupEnd = 0
    sorted.forEach(function (o) {
        if (group.length > 0 && o.start >= groupEnd) {
            groups.push(group)
            group = []
        }
        group.push(o)
        groupEnd = Math.max(groupEnd, o.end)
    })
    if (group.length > 0) groups.push(group)
    var out = []
    groups.forEach(function (g) {
        var ends = []
        g.forEach(function (o) {
            var c = 0
            while (c < ends.length && ends[c] > o.start) c++
            ends[c] = o.end
            out.push(Object.assign({}, o, { col: c }))
        })
        out.slice(out.length - g.length).forEach(function (o) { o.cols = ends.length })
    })
    return out
}

function onDay(occurrences, day) {
    var next = addDays(day, 1)
    return occurrences.filter(function (o) {
        return o.start < next && (o.end > day || (o.end === o.start && o.start >= day))
    })
}
