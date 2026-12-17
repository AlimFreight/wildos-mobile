import QtQuick
import WildShell
import WildShell.Backend

// The home bar. Tap or swipe up: home. Press and hold (380 ms), or swipe up
// and pause (polish doc G1): recent apps. Over an app on wild-compositor the
// swipe carries the live app window under the finger (Main.qml swipeBegin
// and after), and the release decides home or back from where and how fast
// it went. Sideways along the bar: the previous or next app (QuickSwitch.qml).
Item {
    id: edge
    property var shell
    // Where the bar sits: 8pt up on home and in apps, 10 or 12 on panels.
    property real barBottom: 8

    HomeIndicator {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(edge.barBottom)
        pressed: holdTimer.running || drag.active
        visible: !!edge.shell && !edge.shell.locked
        // Over a light app, the bar is ink; over home and a dark app, white.
        color: !!edge.shell && edge.shell.appOpen && edge.shell.panel === "none" && !Theme.dark
               && !Apps.alwaysDark(Windows.activeAppId) ? Theme.textPrimary : Theme.wallText
    }

    // Every decision the bar makes, with the numbers it made it from, so a
    // gesture that went the wrong way can be read back from the journal
    // (and a test can check it) instead of guessed at.
    LoggingCategory {
        id: gestureLog
        name: "wild.shell.gesture"
        defaultLogLevel: LoggingCategory.Info
    }

    // Held on the bar before any drag: the usual long press.
    Timer {
        id: holdTimer
        interval: Theme.gestureHoldMs
        onTriggered: edge.hold()
    }
    function hold() {
        holdTimer.stop()
        console.info(gestureLog, "bar: hold, live", live, "dy", Math.round(drag.dy), "armed before", recentsArmed)
        held = true
        // A pause during the swipe arms recent apps, as Android does: a tick,
        // and the window stays under the finger; letting go then opens them,
        // unless the finger flicks on up, which still goes home. Going there
        // at the pause itself pulled the window away mid-swipe.
        if (live) {
            if (!recentsArmed) {
                recentsArmed = true
                Haptics.threshold()
            }
            return
        }
        // A pointer that has already left the bar was swiping, not holding
        // (see the HoverHandler below).
        if (byPointer && !hover.hovered) shell.goHome()
        else shell.showRecents()
    }
    property bool held: false
    property bool recentsArmed: false
    property bool byPointer: false
    // A live swipe is under way (the app window follows the finger).
    property bool live: false

    // Recent finger positions, for the speed. Measured up to now, not up to
    // the last event: a finger that has stopped sends nothing more, and the
    // speed its last events left behind kept reading as a fling at release
    // and as still moving, so the pause for Recent apps sometimes never
    // came. Over at least 40 ms everywhere (here, TopEdge, Home,
    // BackGesture): events that arrive bunched together on a busy phone
    // would otherwise read as a fling.
    property var samples: []
    function sample(dx, dy) {
        const now = Date.now()
        samples = samples.filter(p => now - p.t < 100).concat([{ t: now, x: dx, y: dy }])
    }
    function speed(axis) {
        const now = Date.now()
        const k = axis || "y"
        const recent = samples.filter(p => now - p.t < 100)
        if (recent.length < 2) return 0
        const a = recent[0], b = recent[recent.length - 1]
        return (b[k] - a[k]) * 1000 / Math.max(40, now - a.t)
    }
    // Which way the swipe went, once it is clear: "", "x" or "y".
    property string axis: ""
    function finishLive(dy, vy) {
        if (!live) return
        live = false
        const armed = recentsArmed
        recentsArmed = false
        const toRecents = armed && !(vy < -Theme.u(310) && -dy > Theme.u(24))
        console.info(gestureLog, "bar: release, dy", Math.round(dy), "vy", Math.round(vy), "armed", armed,
                     "->", toRecents ? "recents" : "swipe end")
        if (toRecents) edge.shell.swipeToRecents()
        else edge.shell.swipeEnd(dy, vy)
    }

    // Swiped up past 48pt and then still (as Android's motion pause): Recent
    // apps. Still is by speed and checked on a clock of its own, not by
    // events: a finger held on glass jitters by a pixel or two, or sends
    // nothing at all. A pause before 48pt is a hold, as on the bar itself.
    // "Still" is under 175pt/s (Android's 0.2 dp/ms): a finger that has
    // nearly stopped counts, as it does on Android; 60pt/s asked for a dead
    // stop, so Recent apps often never came.
    Timer {
        id: pauseCheck
        interval: 16
        repeat: true
        running: drag.active && edge.axis !== "x" && !edge.held
        property real stillSince: 0
        onRunningChanged: stillSince = Date.now()
        onTriggered: {
            const now = Date.now()
            if (Math.hypot(edge.speed("x"), edge.speed("y")) > Theme.u(175)) {
                stillSince = now
                return
            }
            if (now - stillSince >= (drag.dy < -Theme.u(48) ? 80 : Theme.gestureHoldMs)) edge.hold()
        }
    }

    DragHandler {
        id: drag
        target: null
        onActiveChanged: {
            if (active) {
                console.info(gestureLog, "bar: drag starts, live", edge.live)
                holdTimer.stop()
                edge.held = false
                edge.recentsArmed = false
                edge.samples = []
                edge.axis = ""
            } else {
                holdTimer.stop()
                if (edge.axis === "x") {
                    edge.axis = ""
                    edge.shell.quickSwitch.end(dx, edge.speed("x"))
                } else if (edge.live) {
                    edge.finishLive(dy, edge.speed())
                } else if (!edge.held && dy < -Theme.u(24)) {
                    console.info(gestureLog, "bar: drag ends, not live, dy", Math.round(dy), "-> home")
                    edge.shell.goHome()
                } else {
                    console.info(gestureLog, "bar: drag ends, not live, held", edge.held, "dy", Math.round(dy), "-> nothing")
                }
            }
        }
        // translation is back to 0 by the time the drag ends; keep the distance.
        property real dy: 0
        property real dx: 0
        onTranslationChanged: {
            if (!active) return
            dy = translation.y
            dx = translation.x
            edge.sample(dx, dy)
            if (edge.axis === "") {
                const ax = Math.abs(dx), ay = Math.abs(dy)
                if (ax > Theme.u(12) && ax > ay * 1.5 && edge.shell.quickSwitch.begin()) {
                    edge.axis = "x"
                    edge.live = false
                    edge.held = true
                } else if (ay > Theme.u(12)) {
                    edge.axis = "y"
                }
                if (edge.axis !== "") console.info(gestureLog, "bar: axis", edge.axis)
            }
            if (edge.axis === "x") {
                edge.shell.quickSwitch.move(dx)
                return
            }
            if (edge.live) edge.shell.swipeMove(translation.x, translation.y)
        }
    }

    Timer {
        id: cancelCheck
        interval: 60
        onTriggered: if (!drag.active) edge.finishLive(0, 0)
    }

    TapHandler {
        id: tap
        onPressedChanged: {
            if (pressed) {
                // The keyboard goes as soon as the bar is touched, as on
                // Android: left up, the app's window changed under the
                // swipe (a flicker) and stayed up over home.
                Keyboard.hide()
                // From the press itself: the hover state went stale once the
                // bar stayed mapped, and a finger was taken for a pointer
                // leaving the bar, which ended every hold as a swipe home.
                edge.byPointer = tap.point.device.type !== PointerDevice.TouchScreen
                edge.held = false
                edge.recentsArmed = false
                holdTimer.restart()
                edge.live = edge.shell.swipeBegin()
            }
        }
        onTapped: {
            holdTimer.stop()
            console.info(gestureLog, "bar: tap, live", edge.live, "held", edge.held)
            if (edge.live) {
                edge.live = false
                edge.recentsArmed = false
                edge.shell.swipeHome()
            } else if (!edge.held) {
                edge.shell.goHome()
            }
        }
        onCanceled: {
            holdTimer.stop()
            // The drag taking over cancels the tap a moment before it
            // reports itself active; only a cancel with no drag ends the swipe.
            cancelCheck.restart()
        }
    }

    // With a mouse (the emulator), Phoc stops sending motion once the
    // pointer leaves this short bar, even with the button held, so the drag
    // never sees the swipe and the hold timer turns it into Recent apps. The
    // bar sits on the bottom edge, so leaving it while still pressed means
    // the pointer went up: that is the swipe home. A fast swipe can leave
    // before the drag has even started. Touch never leaves early.
    HoverHandler {
        id: hover
        onHoveredChanged: {
            if (!hovered && edge.byPointer && (drag.active || tap.pressed) && !edge.held) {
                holdTimer.stop()
                edge.held = true
                if (edge.live) edge.finishLive(-1e6, -1e6)
                else edge.shell.goHome()
            }
        }
    }
}
