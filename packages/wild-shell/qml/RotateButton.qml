import QtQuick
import WildShell
import WildShell.Backend

// Rotation for the app in front (ScreenRotation, src/rotation.h). Locked (the
// Rotate tile off): turning the phone shows this button in the bottom
// corner for a few seconds and a tap turns the screen to match. Unlocked:
// the app simply follows the phone. Home, the lock screen and the panels
// are always drawn upright, and so is an app whose desktop file says
// X-WildOS-Orientation=portrait (Android's screenOrientation).
Item {
    id: button
    property var shell

    // Not while the screen fades out either: it is turned upright then,
    // while the output is still on, rather than coming back on sideways.
    readonly property bool appInFront: !!shell && !shell.locked && !shell.homeShown
                                       && shell.panel === "none" && Power.screenOn && !Power.fading
                                       && Apps.rotates(Windows.activeAppId) && !shell.androidOpen
    // Upside down only by choice, as on Android.
    readonly property string wanted: ScreenRotation.orientation === "bottom-up" ? "" : ScreenRotation.orientation
    readonly property bool offer: appInFront && System.rotationLocked && wanted !== ""
                                  && wanted !== ScreenRotation.applied
    property bool shown: false

    Binding {
        target: ScreenRotation
        property: "watching"
        value: button.appInFront && ScreenRotation.hasSensor
    }

    // Upright again whenever the shell itself is on screen. Only when it is
    // turned: even a change to the same orientation reaches Android
    // (Waydroid) as a new display.
    onAppInFrontChanged: if (!appInFront && ScreenRotation.applied !== "normal") ScreenRotation.rotateTo("normal")
    // A shell started with the screen left turned puts it upright.
    Component.onCompleted: if (!appInFront && ScreenRotation.applied !== "normal") ScreenRotation.rotateTo("normal")

    // Android still running with none of its apps open is stopped before
    // the screen turns (Main.qml androidHolding); the turn waits for it.
    property string pending: ""
    function turn(orientation) {
        if (shell.androidHolding) {
            pending = orientation
            shell.stopAndroidNow()
            return
        }
        pending = ""
        ScreenRotation.rotateTo(orientation)
    }
    Connections {
        target: button.shell
        function onAndroidHoldingChanged() {
            if (!button.shell.androidHolding && button.pending !== "" && button.appInFront) button.turn(button.pending)
        }
    }
    onWantedChanged: follow()
    Connections {
        target: System
        function onSettingsChanged() { button.follow() }
    }
    function follow() {
        if (appInFront && !System.rotationLocked && wanted !== "") turn(wanted)
    }

    // For the tests (tests/emu/gestures.py).
    LoggingCategory {
        id: rotationLog
        name: "wild.shell.rotation"
    }
    onShownChanged: console.info(rotationLog, shown ? "offering " + wanted : "offer gone")
    onOfferChanged: {
        if (offer) {
            shown = true
            hide.restart()
        } else {
            shown = false
        }
    }
    Timer {
        id: hide
        interval: 5000
        onTriggered: button.shown = false
    }

    Rectangle {
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(16)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(24 + 16)
        width: Theme.u(44)
        height: width
        radius: Theme.radiusControl
        color: Theme.surface1
        opacity: button.shown ? 1 : 0
        scale: tap.pressed ? 0.92 : 1
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        Behavior on scale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
        Glyph {
            anchors.centerIn: parent
            size: Theme.u(22)
            path: "M4 12a8 8 0 0 1 13.7 -5.6M20 12a8 8 0 0 1 -13.7 5.6M18 3v4h-4M6 21v-4h4"
        }
        MouseArea {
            id: tap
            anchors.fill: parent
            onClicked: {
                button.turn(button.wanted)
                Haptics.toggle()
                button.shown = false
            }
        }
    }
}
