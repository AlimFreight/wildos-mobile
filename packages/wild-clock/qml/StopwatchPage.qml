import QtQuick
import Wild.Ui

// Stopwatch: start, pause, laps and reset. It counts from the time it was
// started, so it keeps time with the screen off.
Item {
    id: page
    property double startedAt: 0     // ms, while running
    property double banked: 0        // ms counted before the last start
    property double now: Date.now()
    property var laps: []
    readonly property bool running: startedAt > 0
    readonly property double elapsed: banked + (running ? now - startedAt : 0)

    Timer { interval: 33; repeat: true; running: page.visible && page.running; onTriggered: page.now = Date.now() }

    function text(ms) {
        const cs = Math.floor(ms / 10) % 100, s = Math.floor(ms / 1000) % 60, m = Math.floor(ms / 60000)
        return String(m).padStart(2, "0") + ":" + String(s).padStart(2, "0") + "." + String(cs).padStart(2, "0")
    }
    function startStop() {
        now = Date.now()
        if (running) { banked += now - startedAt; startedAt = 0 }
        else startedAt = now
    }
    function lapOrReset() {
        if (running) laps = [elapsed].concat(laps)
        else { banked = 0; laps = [] }
    }

    Label {
        x: Theme.u(20)
        y: Theme.u(Theme.statusBar + 22)
        text: qsTr("Stopwatch")
        size: Theme.typeLargeTitle
        weight: 600
    }

    Label {
        id: big
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.24
        text: page.text(page.elapsed)
        size: 64
        weight: 250
        font.features: { "tnum": 1 }
    }

    Row {
        id: controls
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: big.bottom
        anchors.topMargin: Theme.u(32)
        spacing: Theme.u(12)
        Button {
            width: Theme.u(140)
            style: "secondary"
            enabled: page.running || page.elapsed > 0
            text: page.running ? qsTr("Lap") : qsTr("Reset")
            onClicked: page.lapOrReset()
        }
        Button {
            width: Theme.u(140)
            text: page.running ? qsTr("Pause") : page.elapsed > 0 ? qsTr("Carry on") : qsTr("Start")
            onClicked: page.startStop()
        }
    }

    ListView {
        anchors.top: controls.bottom
        anchors.topMargin: Theme.u(24)
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(32)
        anchors.rightMargin: Theme.u(32)
        clip: true
        model: page.laps
        delegate: Item {
            required property var modelData
            required property int index
            width: ListView.view.width
            height: Theme.u(44)
            Label { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Lap %1").arg(page.laps.length - index); color: Theme.textSecondary }
            Label {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: page.text(modelData - (index + 1 < page.laps.length ? page.laps[index + 1] : 0))
                font.features: { "tnum": 1 }
            }
        }
    }
}
