import QtQuick
import WildShell
import WildShell.Backend

// Back: a swipe in from the left or right edge over an app. wild-compositor
// takes the swipe from the app (wild_edge_swipe_v1) and hands it here; the
// shell draws the arrow pill at the finger, ticks at the threshold and on a
// release past it sends Back (WindowControl.sendBack, which the compositor
// turns into Escape for a menu or dialog).
//
// Predictive back: while the finger is in, the live window shrinks a
// little away from the edge, the app's own page staying where it is until
// it goes back. Stock Phoc has no edge swipe, so none of this runs there.
Item {
    id: back
    property var shell

    readonly property bool ready: WindowControl.gesturesAvailable
    // Android's edge zone and the inward distance past which letting go is
    // Back: 52 dp on a OnePlus 6T (OxygenOS 11), measured, which is 46pt
    // here. Speed plays no part there: a quick 46 dp flick is not Back, so
    // a stray brush along the edge does not leave the page.
    readonly property real zone: 24
    // Settings > System > Navigation > Back sensitivity moves it between
    // 62 (low) and 30 (high).
    readonly property real threshold: Theme.u(62 - 32 * Style.backSensitivity / 100)

    property string edge: ""
    property real startX: 0
    property real fingerY: 0
    property real pull: 0
    property bool past: false
    property bool predictive: false
    property var samples: []

    // For the tests (tests/emu/gestures.py): what was claimed and sent.
    LoggingCategory {
        id: backLog
        name: "wild.shell.back"
    }
    property bool completed: false
    function claim() {
        if (!ready || !completed) return
        const on = !!shell && !shell.locked
        WindowControl.setBackEdges(on ? zone : 0, on ? zone : 0)
        console.info(backLog, on ? "edges claimed" : "edges released")
    }
    onReadyChanged: claim()
    Component.onCompleted: {
        completed = true
        claim()
    }
    Connections {
        target: back.shell
        function onLockedChanged() { back.claim() }
    }

    Connections {
        target: WindowControl
        function onBackBegin(edge, x, y, appId) { back.begin(edge, x, y, appId) }
        function onBackMove(x, y) { back.move(x, y) }
        function onBackEnd(x, y) { back.finish(x, true) }
        function onBackCancel() { back.finish(back.startX, false) }
        function onBackSent(key, appId) { console.info(backLog, "sent", key, "to", appId) }
    }

    function begin(e, x, y, appId) {
        // A swipe that never had its end (the compositor restarted its
        // side, a lost event) must not leave its window held by the shell.
        if (edge !== "") finish(startX, false)
        console.info(backLog, "swipe from the", e, "edge over", appId)
        edge = e
        startX = x
        fingerY = y
        pull = 0
        past = false
        samples = []
        const s = shell
        // Not while the launch card is still growing the window: that owns it.
        predictive = s.liveState === "" && !s.live.active && appId !== "" && !s.homeShown
        if (predictive) {
            s.live.take(appId, s.homeWindow, s.homeBarWindow)
            s.liveState = "back"
        }
    }

    function move(x, y) {
        if (edge === "") return
        fingerY = y
        pull = Math.max(0, edge === "left" ? x - startX : startX - x)
        const now = Date.now()
        samples = samples.filter(p => now - p.t < 100).concat([{ t: now, d: pull }])
        const isPast = pull > threshold
        if (isPast !== past) {
            past = isPast
            Haptics.crossed(isPast)
        }
        if (predictive) {
            const live = shell.live
            const g = live.geo
            const p = Math.min(1, pull / (threshold * 2))
            const s = 1 - 0.08 * p
            const shift = (edge === "left" ? 1 : -1) * Theme.u(12) * p
            live.set(g.x + g.width * (1 - s) / 2 + shift, g.y + g.height * (1 - s) / 2, s,
                     Theme.radiusCard * p, 1)
        }
    }

    // Up to now, as BottomEdge's: a finger that stopped short and then let
    // go is not flicking, whatever its last events said.
    function speed() {
        const now = Date.now()
        const recent = samples.filter(p => now - p.t < 100)
        if (recent.length < 2) return 0
        const a = recent[0], b = recent[recent.length - 1]
        return (b.d - a.d) * 1000 / Math.max(40, now - a.t)
    }

    // While the shell holds the window it takes no touches, and the
    // compositor starts no new edge swipe: the settle back into place is
    // kept short, so the app answers again at once after Back. At the
    // general 560 ms a quick tap or second Back right after was lost.
    readonly property int settleMs: Theme.ms(250)

    function finish(x, released) {
        if (edge === "") return
        const v = speed()
        // Past the threshold, unless the finger was heading back to the
        // edge when it let go (Android cancels then too).
        const go = released && past && v > -Theme.u(300)
        console.info(backLog, go ? "released past the threshold" : released ? "released short" : "cancelled")
        edge = ""
        pull = 0
        past = false
        if (go) WindowControl.sendBack()
        if (predictive) {
            predictive = false
            const live = shell.live
            const g = live.geo
            live.moveTo(g.x, g.y, 1, 0, 1, settleMs, settled)
            settleGuard.restart()
        }
    }

    function settled() {
        settleGuard.stop()
        shell.live.release()
        if (shell.liveState === "back") shell.liveState = ""
        // Back may have closed the app meanwhile.
        shell.homeIfNothingOpen()
    }

    // A settle that something stopped part way never calls settled(), and
    // the window stayed shrunk and held by the shell, deaf to touch, with
    // every later Back left without its animation (QA Q2).
    Timer {
        id: settleGuard
        interval: back.settleMs + 500
        onTriggered: {
            if (back.shell.liveState !== "back") return
            console.warn(backLog, "the settle after Back never finished; handing the window back")
            back.settled()
        }
    }

    // The arrow pill: grows out of the edge with the finger, filling white
    // with a dark arrow once letting go would go back.
    Rectangle {
        id: pill
        readonly property real grow: Math.min(1, back.pull / back.threshold)
        visible: opacity > 0
        opacity: back.edge !== "" ? Math.min(1, back.pull / Theme.u(24)) : 0
        Behavior on opacity { enabled: back.edge === ""; NumberAnimation { duration: Theme.fadeMs } }
        width: Theme.u(20) + Theme.u(28) * grow
        height: Theme.u(56)
        radius: Theme.radiusTile
        y: Math.max(Theme.u(40), Math.min(back.height - height - Theme.u(40), back.fingerY - height / 2))
        x: back.edge === "right" ? back.width - width - Theme.u(4) * grow : Theme.u(4) * grow
        color: back.past ? Theme.textPrimary : Theme.surface1
        border.color: Theme.border
        border.width: back.past ? 0 : 1
        Behavior on color { ColorAnimation { duration: Theme.ms(150) } }
        Glyph {
            anchors.centerIn: parent
            size: Theme.u(20)
            color: back.past ? Theme.onPrimary : Theme.textPrimary
            path: back.edge === "right" ? "M9 5l7 7-7 7" : "M15 5l-7 7 7 7"
        }
    }
}
