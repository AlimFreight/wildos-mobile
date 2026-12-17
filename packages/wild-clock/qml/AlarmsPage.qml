import QtQuick
import Wild.Ui
import WildClock.Backend

// Alarms: each one's time large, its label and days under it, and a switch.
// Tap one to change it; + adds one.
Item {
    id: page
    property var app
    readonly property var dayNames: [qsTr("Mon"), qsTr("Tue"), qsTr("Wed"), qsTr("Thu"), qsTr("Fri"), qsTr("Sat"), qsTr("Sun")]

    function daysText(days) {
        if (!days || days.length === 0) return qsTr("Once")
        if (days.length === 7) return qsTr("Every day")
        const sorted = days.slice().sort()
        if (sorted.join() === "1,2,3,4,5") return qsTr("Weekdays")
        if (sorted.join() === "6,7") return qsTr("Weekends")
        return sorted.map(d => dayNames[d - 1]).join(", ")
    }
    function timeText(h, m) {
        return String(h).padStart(2, "0") + ":" + String(m).padStart(2, "0")
    }

    Flickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.u(40)
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            width: parent.width
            Gap { size: Theme.statusBar + 22 }
            Item {
                width: parent.width
                height: Theme.u(44)
                Label {
                    x: Theme.u(20)
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Alarms")
                    size: Theme.typeLargeTitle
                    weight: 600
                }
                RoundButton {
                    objectName: "alarm-add"
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(16)
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "plus"
                    onClicked: editor.openFor("")
                    Accessible.name: qsTr("Add an alarm")
                }
            }
            Gap { size: 16 }

            Label {
                visible: Clock.alarms.length === 0
                x: Theme.u(20)
                width: parent.width - Theme.u(40)
                wrapMode: Text.WordWrap
                text: qsTr("No alarms. Tap + to set one.")
                color: Theme.textSecondary
            }

            Repeater {
                model: Clock.alarms
                delegate: Item {
                    id: row
                    required property var modelData
                    width: column.width
                    height: Theme.u(96)
                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.u(16)
                        anchors.rightMargin: Theme.u(16)
                        anchors.topMargin: Theme.u(4)
                        anchors.bottomMargin: Theme.u(4)
                        radius: Theme.u(Theme.radiusCard)
                        color: Theme.card
                        Pressable { anchors.fill: parent; radius: parent.radius; onClicked: editor.openFor(row.modelData.id) }
                        Column {
                            x: Theme.u(20)
                            anchors.verticalCenter: parent.verticalCenter
                            Label {
                                text: page.timeText(row.modelData.hour, row.modelData.minute)
                                size: 40
                                weight: 250
                                color: row.modelData.on ? Theme.textPrimary : Theme.textTertiary
                            }
                            Label {
                                text: (row.modelData.label ? row.modelData.label + ", " : "") + page.daysText(row.modelData.days)
                                size: 14
                                color: Theme.textSecondary
                            }
                        }
                        Switch {
                            anchors.right: parent.right
                            anchors.rightMargin: Theme.u(20)
                            anchors.verticalCenter: parent.verticalCenter
                            checked: row.modelData.on
                            onToggled: (on) => {
                                Clock.setAlarmOn(row.modelData.id, on)
                                if (on) page.app.toast ? page.app.toast(Clock.ringsIn(row.modelData.id)) : null
                            }
                        }
                    }
                }
            }
        }
    }

    AlarmSheet {
        id: editor
        onSaved: (id) => { if (page.app.toast) page.app.toast(Clock.ringsIn(id)) }
    }
}
