import QtQuick
import Wild.Ui
import WildClock.Backend

// Adding or changing an alarm: the time on two wheels, the days it repeats
// on, a label, and Save (and Delete for one that exists).
Item {
    id: editor
    anchors.fill: parent
    property string alarmId: ""
    property int hour: 7
    property int minute: 0
    property var days: []
    signal saved(string id)

    function openFor(id) {
        alarmId = id
        const a = id ? Clock.alarm(id) : null
        const now = new Date()
        hour = a ? a.hour : (now.getHours() + 1) % 24
        minute = a ? a.minute : 0
        days = a ? a.days.slice() : []
        label.text = a ? a.label : ""
        hourWheel.positionViewAtIndex(hour, ListView.Center)
        minuteWheel.positionViewAtIndex(minute, ListView.Center)
        sheet.open = true
    }
    function toggleDay(d) {
        const i = days.indexOf(d)
        const next = days.slice()
        if (i >= 0) next.splice(i, 1); else next.push(d)
        days = next
    }
    function save() {
        let id = alarmId
        if (id) Clock.updateAlarm(id, hour, minute, days, label.text)
        else id = Clock.addAlarm(hour, minute, days, label.text)
        sheet.open = false
        saved(id)
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: sheet.open ? 0.5 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        TapHandler { onTapped: sheet.open = false }
    }

    Sheet {
        id: sheet
        open: false
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(560)
        onClosed: open = false

        Label {
            text: editor.alarmId ? qsTr("Change alarm") : qsTr("New alarm")
            size: 20
            weight: 600
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.u(8)
            Wheel { id: hourWheel; count: 24; value: editor.hour; onPicked: (v) => editor.hour = v }
            Label { anchors.verticalCenter: parent.verticalCenter; text: ":"; size: 40; weight: 250 }
            Wheel { id: minuteWheel; count: 60; value: editor.minute; onPicked: (v) => editor.minute = v }
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.u(6)
            Repeater {
                model: [qsTr("M"), qsTr("T"), qsTr("W"), qsTr("T"), qsTr("F"), qsTr("S"), qsTr("S")]
                delegate: Rectangle {
                    id: day
                    required property string modelData
                    required property int index
                    readonly property bool chosen: editor.days.indexOf(index + 1) >= 0
                    width: Theme.u(42)
                    height: width
                    radius: width / 2
                    color: chosen ? Theme.accent : Theme.controlFill
                    Label {
                        anchors.centerIn: parent
                        text: day.modelData
                        size: 15
                        weight: 600
                        color: day.chosen ? Theme.accentInk : Theme.textPrimary
                    }
                    Pressable { anchors.fill: parent; radius: parent.radius; onClicked: editor.toggleDay(day.index + 1) }
                    Accessible.role: Accessible.CheckBox
                    Accessible.checked: chosen
                    Accessible.name: [qsTr("Monday"), qsTr("Tuesday"), qsTr("Wednesday"), qsTr("Thursday"),
                                      qsTr("Friday"), qsTr("Saturday"), qsTr("Sunday")][index]
                }
            }
        }
        TextField {
            id: label
            width: parent.width
            placeholder: qsTr("Label")
        }
        Row {
            width: parent.width
            spacing: Theme.u(12)
            Button {
                visible: editor.alarmId !== ""
                width: (parent.width - Theme.u(12)) / 2
                text: qsTr("Delete")
                style: "destructive"
                onClicked: { Clock.removeAlarm(editor.alarmId); sheet.open = false }
            }
            Button {
                width: editor.alarmId !== "" ? (parent.width - Theme.u(12)) / 2 : parent.width
                text: qsTr("Save")
                onClicked: editor.save()
            }
        }
    }
}
