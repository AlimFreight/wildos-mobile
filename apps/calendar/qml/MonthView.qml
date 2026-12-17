// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Wild.Ui
import "dates.js" as Dates

// Six weeks of days with a dot per event (in its calendar's colour), and
// the chosen day's events below. Slide sideways for the next month.
Item {
    id: view
    property double month
    property double selected
    property double now
    property int firstDay: 1
    property var occurrences: []
    signal pick(double day)
    signal step(int n)
    signal open(var o)
    signal add(double day)

    readonly property var days: {
        const d = new Date(month)
        return Dates.monthGrid(d.getFullYear(), d.getMonth(), firstDay)
    }
    readonly property var dayEvents: Dates.onDay(occurrences, selected)
    readonly property real cell: (width - Theme.u(16)) / 7

    function eventsOn(day) {
        return Dates.onDay(occurrences, day)
    }

    Item {
        id: grid
        width: parent.width
        height: weekdays.height + Theme.u(6) + 6 * Theme.u(50)

        Row {
            id: weekdays
            x: Theme.u(8)
            height: Theme.u(22)
            Repeater {
                model: 7
                Label {
                    required property int index
                    width: view.cell
                    horizontalAlignment: Text.AlignHCenter
                    text: Qt.locale().standaloneDayName((view.firstDay + index) % 7, Locale.NarrowFormat)
                    size: 13
                    weight: 600
                    color: Theme.textSecondary
                }
            }
        }

        Grid {
            id: cells
            x: Theme.u(8)
            y: weekdays.height + Theme.u(6)
            columns: 7
            Repeater {
                model: view.days
                Item {
                    id: cellItem
                    required property double modelData
                    readonly property bool inMonth: new Date(modelData).getMonth() === new Date(view.month).getMonth()
                    readonly property bool today: Dates.sameDay(modelData, view.now)
                    readonly property bool chosen: Dates.sameDay(modelData, view.selected)
                    readonly property var events: view.eventsOn(modelData)
                    width: view.cell
                    height: Theme.u(50)
                    Accessible.role: Accessible.Button
                    Accessible.name: Qt.locale().toString(new Date(modelData), "dddd d MMMM")
                        + (events.length > 0 ? ", " + qsTr("%n events", "", events.length) : "")

                    AccentFill {
                        visible: cellItem.today
                        width: Theme.u(36)
                        height: width
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: Theme.u(2)
                    }
                    Rectangle {
                        visible: cellItem.chosen && !cellItem.today
                        width: Theme.u(36)
                        height: width
                        radius: width / 2
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: Theme.u(2)
                        color: Theme.surface2
                        border.color: Theme.border
                        border.width: 1
                    }
                    Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: Theme.u(2)
                        height: Theme.u(36)
                        verticalAlignment: Text.AlignVCenter
                        text: new Date(cellItem.modelData).getDate()
                        size: 16
                        weight: cellItem.today || cellItem.chosen ? 700 : 500
                        color: cellItem.today ? Theme.accentInk : Theme.textPrimary
                        opacity: cellItem.inMonth ? 1 : 0.35
                    }
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: Theme.u(41)
                        spacing: Theme.u(3)
                        Repeater {
                            model: cellItem.events.slice(0, 3)
                            Rectangle {
                                required property var modelData
                                width: Theme.u(5)
                                height: width
                                radius: width / 2
                                color: modelData.color || Theme.accent
                                opacity: cellItem.inMonth ? 1 : 0.4
                            }
                        }
                    }
                    Pressable {
                        anchors.fill: parent
                        radius: Theme.u(14)
                        onClicked: view.pick(cellItem.modelData)
                        onDoubleClicked: view.add(cellItem.modelData)
                    }
                }
            }
        }

        // A sideways slide over the grid changes the month.
        DragHandler {
            id: slide
            target: null
            xAxis.enabled: true
            yAxis.enabled: false
            onActiveChanged: {
                if (!active) {
                    const dx = centroid.position.x - centroid.pressPosition.x
                    if (Math.abs(dx) > Theme.u(60)) view.step(dx < 0 ? 1 : -1)
                }
            }
        }
    }

    Rectangle {
        id: rule
        anchors.top: grid.bottom
        anchors.topMargin: Theme.u(6)
        width: parent.width
        height: 1
        color: Theme.divider
    }

    Flickable {
        id: dayList
        anchors.top: rule.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        contentHeight: dayColumn.height + Theme.u(24)
        Stretch { target: dayList }

        Column {
            id: dayColumn
            width: parent.width
            spacing: Theme.u(10)
            Item { width: 1; height: Theme.u(6) }
            Label {
                objectName: "calendar-day-title"
                x: Theme.u(22)
                text: Dates.dayTitle(view.selected, Qt.locale(), view.now)
                size: Theme.typeSection
                weight: 600
                color: Theme.textSecondary
            }
            EventList {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.u(16)
                anchors.rightMargin: Theme.u(16)
                visible: view.dayEvents.length > 0
                day: view.selected
                events: view.dayEvents
                onOpen: (o) => view.open(o)
            }
            Item {
                visible: view.dayEvents.length === 0
                width: parent.width
                height: Theme.u(64)
                Label {
                    x: Theme.u(22)
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Nothing planned")
                    size: 16
                    color: Theme.textSecondary
                }
                Label {
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(22)
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Add an event")
                    size: 15
                    weight: 600
                    color: Theme.accent
                    Pressable {
                        anchors.fill: parent
                        anchors.margins: -Theme.u(12)
                        onClicked: view.add(view.selected)
                    }
                }
            }
        }
    }
}
