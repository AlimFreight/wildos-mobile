import QtQuick
import Wild.Ui
import WildClock.Backend

// Clock: Alarms, Timer and Stopwatch, and the ringing screen over them when
// an alarm or the timer goes off.
AppWindow {
    id: win
    // "Alarm" is not translated: wild-shell lets a Clock window with this
    // title show over the lock screen, and only while it rings.
    title: Launcher.ringing !== "" ? "Alarm" : qsTr("Clock")
    color: Theme.bgApp
    reducedMotion: Platform.reducedMotion
    textScale: Platform.textScale
    previewChrome: Platform.previewChrome
    initialPage: Component { ClockHome { app: win } }

    function bringUp() {
        win.visible = true
        win.raise()
        win.requestActivate()
    }

    Connections {
        target: Launcher
        function onShowRequested() { win.bringUp() }
        function onRingingChanged() { if (Launcher.ringing !== "") win.bringUp() }
    }

    // A line at the bottom for a moment ("Rings in 7 h 12 min").
    function toast(text) {
        if (!text) return
        toastLabel.text = text
        toastBox.opacity = 1
        toastTimer.restart()
    }
    Rectangle {
        id: toastBox
        parent: win.contentItem
        z: 90
        opacity: 0
        visible: opacity > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(110) + Theme.bottomInset
        width: toastLabel.implicitWidth + Theme.u(40)
        height: Theme.u(44)
        radius: Theme.u(Theme.radiusControl)
        color: Theme.surface3
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        Label { id: toastLabel; anchors.centerIn: parent; size: 15 }
    }
    Timer { id: toastTimer; interval: 2600; onTriggered: toastBox.opacity = 0 }

    RingScreen {
        anchors.fill: parent
        z: 100
        what: Launcher.ringing
        onDone: {
            Launcher.ringing = ""
            // Opened only to ring: nothing of Clock is left behind, so over
            // the lock screen the lock comes straight back.
            if (!win.openedByHand) Qt.quit()
        }
    }
    // Opened by the person (not by wild-alarmd to ring).
    property bool openedByHand: Launcher.ringing === ""
    Connections {
        target: Launcher
        function onShowRequested() { win.openedByHand = true }
    }
}
