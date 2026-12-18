import QtQuick
import WildShell
import WildShell.Backend

// The top edge, the whole width: pull down for the pull-down (D58). It
// comes under the finger from the first pixel and settles on release by
// how far and how fast the finger went. A tap opens it too. Two fingers
// pull the full controls down at once.
//
// The surface covers the screen but takes input only along the top edge
// until a pull starts; then it takes the whole screen (and the panels
// surface, mapped above it for the pull-down, lets the finger through), so
// the pull never loses the finger. Phoc stops sending a pointer's motion
// once it leaves the surface it pressed on.
Item {
    id: edge
    property var shell
    readonly property real strip: Theme.u(32)

    // Shows the time and status over apps; home and panels draw their own.
    // Every board puts it at the same height, so it is the same bar as on
    // home, not one squeezed into the pull strip.
    StatusBar {
        anchors.left: parent.left
        anchors.right: parent.right
        visible: !!edge.shell && !edge.shell.homeShown && !edge.shell.locked && !edge.shell.panelCovers
        // Over an app: dark ink on the light theme, unless the app keeps a
        // dark look of its own.
        ink: Theme.dark || Apps.alwaysDark(Windows.activeAppId) ? Theme.wallText : Theme.textPrimary
    }

    function takeScreen(all) {
        const win = edge.Window.window
        if (!win) return
        Compositor.setInputRegion(win, all ? Qt.rect(0, 0, 0, 0) : Qt.rect(0, 0, win.width, edge.strip))
    }
    onHeightChanged: takeScreen(false)
    Component.onCompleted: takeScreen(false)

    property var samples: []
    function speed() {
        const now = Date.now()
        const recent = samples.filter(p => now - p.t < 100)
        if (recent.length < 2) return 0
        const a = recent[0], b = recent[recent.length - 1]
        return b.t > a.t ? (b.y - a.y) * 1000 / Math.max(40, b.t - a.t) : 0
    }

    // A second finger down at any point of the pull asks for the full
    // controls. Passive point handlers, so the drag keeps its grab.
    property bool twoFingers: false
    PointHandler {
        id: finger1
        acceptedDevices: PointerDevice.TouchScreen
        grabPermissions: PointerHandler.ApprovesTakeOverByAnything
    }
    PointHandler {
        id: finger2
        acceptedDevices: PointerDevice.TouchScreen
        grabPermissions: PointerHandler.ApprovesTakeOverByAnything
        onActiveChanged: if (active && finger1.active && drag.active && !edge.twoFingers) {
            edge.twoFingers = true
            Haptics.threshold()
        }
    }

    // The emulator has one pointer: tests/emu make the two-finger pull
    // through TestHooks (WILD_SHELL_TEST=1 only).
    Connections {
        target: TestHooks
        function onTwoFingerPull() {
            edge.twoFingers = true
            edge.release(edge.height * 0.5, 0)
        }
    }

    // Opens it, or lets it go back up, once the finger is off.
    function release(dy, v) {
        takeScreen(false)
        const far = dy > Theme.u(56)
        const fast = v > Theme.u(350)
        // Set the panel before ending the pull: the other order unmaps the
        // panels window and maps it again in one go, and Phoc ends the
        // shell for a surface it never configured.
        if ((far || fast) && v > -Theme.u(300)) edge.shell.panel = twoFingers ? "controls" : "shade"
        twoFingers = false
        edge.shell.panelDrag = 0
        edge.shell.panelPulling = ""
    }

    // Not during first-run setup (Main.qml inSetup).
    readonly property bool pullable: !!edge.shell && !edge.shell.inSetup
    DragHandler {
        id: drag
        enabled: edge.pullable
        target: null
        xAxis.enabled: false
        // Down only; the first pixel already moves the pull-down.
        dragThreshold: 1
        property real dy: 0
        onActiveChanged: {
            if (active) {
                dy = 0
                edge.twoFingers = finger1.active && finger2.active
                edge.samples = []
                edge.takeScreen(true)
                edge.shell.panelDrag = 0.001
                edge.shell.panelPulling = "shade"
            } else {
                edge.release(dy, edge.speed())
            }
        }
        onTranslationChanged: {
            if (!active) return
            dy = translation.y
            const now = Date.now()
            edge.samples = edge.samples.filter(p => now - p.t < 150).concat([{ t: now, y: dy }])
            edge.shell.panelDrag = Math.max(0.001, Math.min(1, dy / Math.max(1, edge.height)))
        }
    }

    // With the input region still only the strip (the first moments of a
    // fast mouse pull), a pointer that leaves while pressed went down: open.
    HoverHandler {
        onHoveredChanged: {
            if (hovered || !(drag.active || tap.pressed) || !edge.pullable) return
            edge.takeScreen(false)
            edge.shell.panel = "shade"
            edge.shell.panelDrag = 0
            edge.shell.panelPulling = ""
        }
    }

    TapHandler {
        id: tap
        enabled: edge.pullable
        onPressedChanged: {
            if (pressed) edge.takeScreen(true)
            else restore.restart()
        }
        onTapped: edge.shell.panel = "shade"
    }
    // The recording chip, whichever status bar draws it: home and the panels
    // draw their own under this strip, which takes every touch along the
    // top, so a tap on their chip opened the pull-down and never stopped
    // the recording.
    MouseArea {
        visible: ScreenRecorder.recording && !!edge.shell && !edge.shell.locked
        x: Theme.u(22)
        width: Theme.u(76)
        height: edge.strip
        onClicked: ScreenRecorder.stop()
    }

    // Back to the strip once the finger is up, unless a pull took over:
    // the drag reports itself active a moment after the tap lets go.
    Timer {
        id: restore
        interval: 60
        onTriggered: if (!drag.active) edge.takeScreen(false)
    }
}
