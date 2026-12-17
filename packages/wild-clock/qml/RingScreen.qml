import QtQuick
import Wild.Ui
import WildClock.Backend

// An alarm or the timer going off: the time, what it is, and Stop. An
// alarm also offers Snooze (ten minutes). It rings until one is pressed, or
// for ten minutes.
Rectangle {
    id: ring
    property string what: ""
    signal done()
    readonly property bool isTimer: what === "timer"
    readonly property var alarmData: isTimer || what === "" ? ({}) : Clock.alarm(what)
    property date now: new Date()

    visible: what !== ""
    color: Theme.bgApp
    onVisibleChanged: if (visible) Clock.startRinging(); else Clock.stopRinging()
    Component.onCompleted: if (visible) Clock.startRinging()
    Timer { interval: 1000; repeat: true; running: ring.visible; onTriggered: ring.now = new Date() }
    Connections {
        target: Clock
        // Rang out (ten minutes) with nobody there.
        function onRingingChanged() { if (!Clock.ringing && ring.visible) ring.done() }
    }
    // Taps on whatever is under it go nowhere.
    MouseArea { anchors.fill: parent }

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.22
        spacing: Theme.u(8)
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Qt.formatTime(ring.now, "HH:mm")
            size: 88
            weight: 200
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: ring.isTimer ? qsTr("Time is up") : (ring.alarmData.label || qsTr("Alarm"))
            size: 22
            weight: 500
            color: Theme.textSecondary
        }
    }

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(72) + Theme.bottomInset
        spacing: Theme.u(14)
        Button {
            visible: !ring.isTimer
            width: Theme.u(280)
            style: "secondary"
            text: qsTr("Snooze for 10 minutes")
            onClicked: { Clock.snooze(ring.what, 10); ring.done() }
        }
        Button {
            width: Theme.u(280)
            text: qsTr("Stop")
            onClicked: { Clock.stopRinging(); ring.done() }
        }
    }
}
