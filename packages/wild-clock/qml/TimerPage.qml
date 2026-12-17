import QtQuick
import Wild.Ui
import WildClock.Backend

// Timer: set hours, minutes and seconds on wheels (or a quick length) and
// start. wild-alarmd rings it, so it goes off with Clock closed or the
// phone asleep.
Item {
    id: page
    property int hours: 0
    property int minutes: 5
    property int seconds: 0
    property double now: Date.now()
    readonly property bool running: Clock.timerEnd > now
    readonly property int secondsLeft: running ? Math.ceil((Clock.timerEnd - now) / 1000) : 0

    Timer { interval: 250; repeat: true; running: page.visible && page.running; onTriggered: page.now = Date.now() }
    onVisibleChanged: now = Date.now()

    function clock(s) {
        const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60, sec = s % 60
        return (h > 0 ? h + ":" + String(m).padStart(2, "0") : String(m)) + ":" + String(sec).padStart(2, "0")
    }

    Label {
        x: Theme.u(20)
        y: Theme.u(Theme.statusBar + 22)
        text: qsTr("Timer")
        size: Theme.typeLargeTitle
        weight: 600
    }

    // Setting it.
    Column {
        visible: !page.running
        anchors.centerIn: parent
        spacing: Theme.u(24)
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.u(4)
            Wheel { count: 24; value: page.hours; onPicked: (v) => page.hours = v; width: Theme.u(84) }
            Label { anchors.verticalCenter: parent.verticalCenter; text: ":"; size: 40; weight: 250 }
            Wheel { count: 60; value: page.minutes; onPicked: (v) => page.minutes = v; width: Theme.u(84) }
            Label { anchors.verticalCenter: parent.verticalCenter; text: ":"; size: 40; weight: 250 }
            Wheel { count: 60; value: page.seconds; onPicked: (v) => page.seconds = v; width: Theme.u(84) }
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.u(8)
            Repeater {
                model: [1, 3, 5, 10, 15]
                delegate: Rectangle {
                    required property int modelData
                    width: Theme.u(56)
                    height: Theme.u(36)
                    radius: Theme.u(18)
                    color: Theme.controlFill
                    Label { anchors.centerIn: parent; text: qsTr("%1 min").arg(parent.modelData); size: 13; weight: 600 }
                    Pressable { anchors.fill: parent; radius: parent.radius; onClicked: Clock.startTimer(parent.modelData * 60) }
                }
            }
        }
        Button {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Theme.u(200)
            text: qsTr("Start")
            enabled: page.hours + page.minutes + page.seconds > 0
            onClicked: Clock.startTimer(page.hours * 3600 + page.minutes * 60 + page.seconds)
        }
    }

    // Running.
    Column {
        visible: page.running
        anchors.centerIn: parent
        spacing: Theme.u(28)
        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Theme.u(260)
            height: width
            // How much of the timer is left, as a ring.
            Canvas {
                id: ring
                anchors.fill: parent
                property real fraction: Clock.timerSeconds > 0 ? page.secondsLeft / Clock.timerSeconds : 0
                onFractionChanged: requestPaint()
                onPaint: {
                    const c = getContext("2d")
                    c.reset()
                    const r = width / 2 - Theme.u(6)
                    c.lineWidth = Theme.u(8)
                    c.lineCap = "round"
                    c.strokeStyle = Theme.controlFill
                    c.beginPath(); c.arc(width / 2, height / 2, r, 0, 2 * Math.PI); c.stroke()
                    c.strokeStyle = Theme.accent
                    c.beginPath(); c.arc(width / 2, height / 2, r, -Math.PI / 2, -Math.PI / 2 + 2 * Math.PI * fraction); c.stroke()
                }
            }
            Label {
                anchors.centerIn: parent
                text: page.clock(page.secondsLeft)
                size: 56
                weight: 250
            }
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.u(12)
            Button { text: qsTr("Cancel"); style: "secondary"; width: Theme.u(140); onClicked: Clock.cancelTimer() }
            Button {
                text: qsTr("+1 min")
                width: Theme.u(140)
                onClicked: Clock.startTimer(page.secondsLeft + 60)
            }
        }
    }
}
