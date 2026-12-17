// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Wild.Ui
import "dates.js" as Dates

// One day's events as a Settings-style card: a bar in the calendar's
// colour, the title, the time and the place.
ListGroup {
    id: group
    property double day
    property var events: []
    signal open(var o)

    Repeater {
        model: group.events
        Item {
            id: row
            required property var modelData
            width: parent.width
            height: Math.max(Theme.u(64), texts.height + Theme.u(22))
            Accessible.role: Accessible.Button
            Accessible.name: modelData.title + ", " + Dates.timeRange(modelData, group.day)

            Rectangle {
                id: bar
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.u(4)
                height: parent.height - Theme.u(24)
                radius: width / 2
                color: row.modelData.color || Theme.accent
            }
            Column {
                id: texts
                anchors.left: bar.right
                anchors.leftMargin: Theme.u(14)
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(28)
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.u(2)
                Label {
                    width: parent.width
                    text: row.modelData.title || qsTr("Event")
                    size: 16
                    weight: 600
                    elide: Text.ElideRight
                }
                Label {
                    width: parent.width
                    text: Dates.timeRange(row.modelData, group.day)
                          + (row.modelData.location ? ", " + row.modelData.location : "")
                    size: 14
                    color: Theme.textSecondary
                    elide: Text.ElideRight
                }
            }
            Icon {
                visible: row.modelData.hasReminders
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                name: "bell"
                size: 16
                opacity: 0.6
            }
            Pressable {
                anchors.fill: parent
                anchors.leftMargin: -Theme.u(16)
                anchors.rightMargin: -Theme.u(16)
                onClicked: group.open(row.modelData)
            }
        }
    }
}
