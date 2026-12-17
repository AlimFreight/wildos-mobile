// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Wild.Ui

// Calendar: the month, week, day and list views, with events, editing,
// imports and the calendar list pushed over them.
AppWindow {
    id: win
    title: qsTr("Calendar")
    color: Theme.bgApp
    textScale: appTextScale
    previewChrome: appPreview
    initialPage: Component { CalendarPage { app: win } }

    readonly property Component eventPage: Component { EventPage { app: win } }
    readonly property Component editPage: Component { EditEventPage { app: win } }
    readonly property Component importPage: Component { ImportPage { app: win } }
    readonly property Component calendarsPage: Component { CalendarsPage { app: win } }

    // The calendars and their colours, shared by every page.
    property var calendars: []
    function loadCalendars() {
        Cal.call("calendars", {}, r => { if (r.ok) win.calendars = r.calendars })
    }
    function calendar(id) {
        for (const c of calendars) if (c.id === id) return c
        return null
    }
    Connections { target: Cal; function onChanged() { win.loadCalendars() } }
    Component.onCompleted: {
        loadCalendars()
        if (offeredFile.length > 0) Qt.callLater(() => openImport(offeredFile))
    }

    function openEvent(o) { win.stack.push(eventPage, { eventId: o.id, occurrence: o }) }
    // start: where a new event goes (ms); event: the one to edit.
    function newEvent(start, allDay) { win.stack.push(editPage, { start: start, allDayStart: !!allDay }) }
    function editEvent(event) { win.stack.push(editPage, { original: event }) }
    function openImport(file) { win.stack.push(importPage, { offered: file || "" }) }
    function openCalendars() { win.stack.push(calendarsPage, {}) }

    function toast(text) {
        toastLabel.text = text
        toastBox.opacity = 1
        toastTimer.restart()
    }

    Rectangle {
        id: toastBox
        parent: win.contentItem
        z: 100
        opacity: 0
        visible: opacity > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(40) + Theme.bottomInset
        width: Math.min(parent.width - Theme.u(40), toastLabel.implicitWidth + Theme.u(40))
        height: Theme.u(48)
        radius: Theme.u(Theme.radiusControl)
        color: Theme.surface3
        border.color: Theme.border
        border.width: 1
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        Label {
            id: toastLabel
            anchors.centerIn: parent
            width: parent.width - Theme.u(40)
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideMiddle
            size: 15
            weight: 500
        }
        Timer { id: toastTimer; interval: 2600; onTriggered: toastBox.opacity = 0 }
    }
}
