import QtQuick
import WildShell
import WildShell.Backend

// Opening grows a card out of the app's icon; closing shrinks it back in.
// On wild-compositor the card is only the splash: once the app's window
// exists it takes the card's place mid-growth and finishes the motion
// itself, so what lands is the live app, not a picture of it.
// The card shows the app's icon (the design's splash) and stays up
// until the app's window has appeared, so the app is never shown half drawn.
// Motion from the prototype: scale 0.14 to 1 and radius 140 to 48 over
// 560 ms, opacity over 380 ms, all on the shell curve.
Item {
    id: launch
    property string mode: "none"  // open, close, none
    property string appKey
    property point origin
    signal opened()
    signal closed()
    // The app never put up a window: it failed to start, or it isn't real
    // (the dev shell's stand-ins). Revealing would show an empty screen.
    signal failed()

    property var shell
    // The live window has taken over from the card.
    property bool handed: false
    readonly property bool liveOk: WindowControl.available && !!shell

    function handOver() {
        if (handed || !liveOk || mode !== "open" || !appReady) return
        handed = true
        shell.lastTransition = "window"
        shell.live.take(shell.windowOf(appKey) || Apps.appIdFor(appKey), launch.Window.window, launch.Window.window)
        pushLive()
    }
    function pushLive() {
        if (!handed) return
        const s = card.scale
        const g = shell.live.geo
        const p = shell.live.scaledAbout(origin.x, origin.y, s)
        // The card's corner, flattening to square as the window fills the screen.
        const r = Theme.u(19.6 + 28.4 * (s - 0.14) / 0.86) * Math.max(0, Math.min(1, (1 - s) / 0.2))
        shell.live.set(p.x, p.y, s, r, card.opacity)
    }
    Connections {
        target: card
        function onScaleChanged() { launch.pushLive() }
        function onOpacityChanged() { launch.pushLive() }
    }

    visible: card.opacity > 0 || mode !== "none"

    property bool grown: false
    property bool appReady: false

    onModeChanged: {
        handed = false
        if (mode === "open") {
            // An app that is already running has its window ready: Main.qml
            // raised it, and no new map or activation will come (it was still
            // the active app behind home), so waiting would hit the timeout.
            appReady = !!shell && shell.windowOf(appKey) !== ""
            grown = false
            card.scale = 0.14
            card.opacity = 0
            openAnim.restart()
            readyTimeout.restart()
            handOver()
        } else if (mode === "close") {
            openAnim.stop()
            card.scale = 1
            card.opacity = 1
            closeAnim.restart()
        }
    }

    Connections {
        target: Windows
        function onAppMapped(appId) {
            // Not Waydroid's own window: it covers the screen while Android
            // starts, before the Android app asked for has a window.
            if (launch.mode === "open" && appId !== "Waydroid") launch.appReady = true
        }
        function onActiveChanged() {
            if (launch.mode === "open" && Apps.desktopId(Windows.activeAppId) === Apps.desktopId(launch.appKey)) {
                launch.appReady = true
            }
        }
    }

    // Apps that never report a window being activated (or are slow under
    // emulation) still get revealed eventually, as long as a window exists.
    // An Android app whose Android has stopped (it stops when none is open)
    // waits for Android to start, 35 to 45 s here; the card shows its icon
    // all that time rather than giving up to a black screen.
    Timer {
        id: readyTimeout
        interval: launch.appKey.startsWith("waydroid.") ? 75000 : 8000
        onTriggered: {
            if (launch.mode !== "open") return
            if (launch.shell && launch.shell.windowOf(launch.appKey) !== "") {
                launch.appReady = true
            } else {
                launch.failed()
            }
        }
    }

    function maybeReveal() {
        if (mode === "open" && grown && appReady) {
            opened()
        }
    }
    onGrownChanged: maybeReveal()
    onAppReadyChanged: {
        handOver()
        maybeReveal()
    }

    Rectangle {
        id: card
        width: launch.width
        height: launch.height
        color: Theme.bgApp
        // On screen the corner goes from 140 x 0.14 = 19.6 to 48 as it grows.
        radius: Theme.u(19.6 + 28.4 * (scale - 0.14) / 0.86) / Math.max(scale, 0.14)
        clip: true
        transformOrigin: Item.TopLeft
        // Still animated after the hand-over, to drive the live window.
        visible: !launch.handed
        // Scale about the icon centre.
        x: launch.origin.x * (1 - scale)
        y: launch.origin.y * (1 - scale)
        opacity: 0

        // The app's own icon and nothing else: the name under it only said
        // again what the icon already does (2026-11-28).
        AppIcon {
            anchors.centerIn: parent
            size: Theme.u(96)
            source: launch.appKey ? Apps.icon(launch.appKey) : ""
        }
    }

    ParallelAnimation {
        id: openAnim
        NumberAnimation { target: card; property: "scale"; to: 1; duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        NumberAnimation { target: card; property: "opacity"; to: 1; duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        onFinished: launch.grown = true
    }

    ParallelAnimation {
        id: closeAnim
        NumberAnimation { target: card; property: "scale"; to: 0.14; duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        NumberAnimation { target: card; property: "opacity"; to: 0; duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        onFinished: launch.closed()
    }
}
