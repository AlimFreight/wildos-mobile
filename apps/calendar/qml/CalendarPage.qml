// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Wild.Ui
import "dates.js" as Dates

// The calendar's home. There is no Calendar board, so it is built from the
// boards' language: the Messages list's 32 point title with the gradient
// add button, a segmented control (Style board) for Month, Week, Day and
// List, the Settings cards for the day's events, and the accent gradient
// marking today, as the Icons board's calendar glyph does.
Item {
    id: page
    property var app
    property Item pageStack

    property string view: appStartState === "week" ? "week" : appStartState === "day" ? "day"
                        : appStartState === "list" ? "list" : "month"
    property double now: Date.now()
    property double selected: Dates.startOfDay(now)
    property double month: Dates.addMonths(selected, 0)
    readonly property int firstDay: Qt.locale().firstDayOfWeek

    // What the current view shows, from wild-pim through the broker.
    property double rangeStart: 0
    property double rangeEnd: 0
    property var occurrences: []
    property bool loading: false

    function range() {
        if (view === "month") {
            const d = new Date(month)
            const grid = Dates.monthGrid(d.getFullYear(), d.getMonth(), firstDay)
            return [grid[0], Dates.addDays(grid[41], 1)]
        }
        if (view === "week") {
            const s = Dates.startOfWeek(selected, firstDay)
            return [s, Dates.addDays(s, 7)]
        }
        if (view === "day") return [selected, Dates.addDays(selected, 1)]
        const today = Dates.startOfDay(now)
        return [today, Dates.addDays(today, 90)]
    }
    function load() {
        const r = range()
        rangeStart = r[0]
        rangeEnd = r[1]
        loading = true
        Cal.call("occurrences", { from: r[0], to: r[1] }, res => {
            loading = false
            if (res.ok && r[0] === page.rangeStart && r[1] === page.rangeEnd) page.occurrences = res.occurrences
        })
    }
    onViewChanged: load()
    onMonthChanged: if (view === "month") load()
    onSelectedChanged: {
        const r = range()
        if (r[0] !== rangeStart || r[1] !== rangeEnd) load()
        if (view === "month" && !Dates.sameDay(Dates.addMonths(selected, 0), month)) month = Dates.addMonths(selected, 0)
    }
    Connections { target: Cal; function onChanged() { page.load() } }
    Component.onCompleted: load()
    // The day turns over, and the now line moves.
    Timer { interval: 60000; running: true; repeat: true; onTriggered: page.now = Date.now() }

    function step(n) {
        if (view === "month") { month = Dates.addMonths(month, n); selected = n === 0 ? selected : month }
        else if (view === "week") selected = Dates.addDays(selected, 7 * n)
        else if (view === "day") selected = Dates.addDays(selected, n)
    }
    function goToday() {
        now = Date.now()
        selected = Dates.startOfDay(now)
        month = Dates.addMonths(selected, 0)
    }

    readonly property string title: {
        const d = new Date(view === "month" ? month : selected)
        if (view === "list") return qsTr("Upcoming")
        return Qt.locale().standaloneMonthName(d.getMonth(), Locale.LongFormat)
    }
    readonly property string year: {
        const d = new Date(view === "month" ? month : selected)
        return view === "list" ? "" : String(d.getFullYear())
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    Item {
        id: header
        width: parent.width
        y: Theme.topInset + Theme.u(56 - 34 + 8)
        height: Theme.u(44)

        Row {
            x: Theme.u(22)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(8)
            Label {
                objectName: "calendar-title"
                text: page.title
                size: 34
                weight: 600
                tracking: -0.015
                Accessible.role: Accessible.Heading
            }
            Label {
                anchors.baseline: parent.children[0].baseline
                text: page.year
                size: 34
                weight: 400
                tracking: -0.015
                color: Theme.textSecondary
            }
        }
        Row {
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(20)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(10)
            IconButton {
                objectName: "calendar-more"
                path: "M5 10.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0-2.8zM12 10.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0-2.8zM19 10.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0-2.8z"
                filled: true
                label: qsTr("More")
                onClicked: moreSheet.open = true
            }
            Item {
                objectName: "calendar-add"
                width: Theme.u(44)
                height: width
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("New event")
                AccentFill { anchors.fill: parent }
                Icon {
                    anchors.centerIn: parent
                    name: "plus"
                    size: 22
                    color: Theme.accentInk
                }
                Pressable {
                    anchors.fill: parent
                    radius: width / 2
                    onClicked: {
                        // The next whole hour on the day being looked at.
                        const n = new Date()
                        const d = new Date(page.selected)
                        d.setHours(n.getHours() + 1, 0, 0, 0)
                        page.app.newEvent(d.getTime(), false)
                    }
                }
            }
        }
    }

    SegmentedControl {
        id: views
        objectName: "calendar-views"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(14)
        segmentHeight: 40
        options: [["month", qsTr("Month")], ["week", qsTr("Week")], ["day", qsTr("Day")], ["list", qsTr("List")]]
        current: page.view
        onPicked: (v) => page.view = v
    }

    Item {
        id: body
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: views.bottom
        anchors.topMargin: Theme.u(12)
        anchors.bottom: parent.bottom

        Loader {
            anchors.fill: parent
            active: Cal.access !== "denied" && Cal.access !== "unavailable"
            sourceComponent: page.view === "month" ? monthView : page.view === "list" ? listView : timeView
        }

        Column {
            visible: Cal.access === "denied" || Cal.access === "unavailable"
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(140)
            width: parent.width - Theme.u(80)
            spacing: Theme.u(8)
            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: Cal.access === "denied" ? qsTr("Calendar is not allowed to see your calendar")
                                              : qsTr("Your calendar is not available")
                size: 20
                weight: 600
            }
            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: Cal.access === "denied" ? qsTr("You can allow it in Settings, under Apps, Calendar.")
                                              : qsTr("The phone's calendar store is not running.")
                size: 15
                color: Theme.textSecondary
            }
        }
    }

    Component {
        id: monthView
        MonthView {
            month: page.month
            selected: page.selected
            now: page.now
            firstDay: page.firstDay
            occurrences: page.occurrences
            onPick: (day) => page.selected = day
            onStep: (n) => page.step(n)
            onOpen: (o) => page.app.openEvent(o)
            onAdd: (day) => {
                const d = new Date(day)
                d.setHours(new Date().getHours() + 1, 0, 0, 0)
                page.app.newEvent(d.getTime(), false)
            }
        }
    }
    Component {
        id: timeView
        TimeGrid {
            days: page.view === "week" ? 7 : 1
            first: page.view === "week" ? Dates.startOfWeek(page.selected, page.firstDay) : page.selected
            selected: page.selected
            now: page.now
            occurrences: page.occurrences
            onStep: (n) => page.step(n)
            onPick: (day) => { page.selected = day; page.view = "day" }
            onOpen: (o) => page.app.openEvent(o)
            onAdd: (t) => page.app.newEvent(t, false)
        }
    }
    Component {
        id: listView
        AgendaView {
            now: page.now
            occurrences: page.occurrences
            onOpen: (o) => page.app.openEvent(o)
        }
    }

    Sheet {
        id: moreSheet
        open: false
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(300)
        onClosed: open = false
        ListGroup {
            width: parent.width
            ListRow {
                icon: "restart"
                title: qsTr("Today")
                subtitle: Qt.locale().toString(new Date(page.now), "dddd d MMMM")
                onClicked: { moreSheet.open = false; page.goToday() }
            }
            ListRow {
                objectName: "calendar-import"
                icon: "download"
                title: qsTr("Open an invitation")
                subtitle: qsTr(".ics files in Downloads")
                onClicked: { moreSheet.open = false; page.app.openImport("") }
            }
            ListRow {
                icon: "apps"
                title: qsTr("Calendars")
                subtitle: qsTr("Which to show, and their colours")
                onClicked: { moreSheet.open = false; page.app.openCalendars() }
            }
        }
    }
}
