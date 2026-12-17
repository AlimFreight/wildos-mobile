import QtQuick
import WildShell
import WildShell.Backend

// One app window moved by the shell through wild-compositor
// (WindowControl, D48): position, scale, corner radius and opacity, in
// screen pixels, sent with the next frame of the shell window that is
// drawing the rest of the transition, so both land together.
//
// take() starts controlling a window, moveTo() animates it on the shell
// curve, throwTo() lets it go from a gesture, release() hands it back to the
// compositor. Anything still running is interrupted by the next take(),
// set(), moveTo() or throwTo(), from where it is.
Item {
    id: live
    property string appId: ""
    // The shell window drawn under the app window, and the one whose frames
    // carry the changes.
    property var above: null
    property var sync: null
    property rect geo: Qt.rect(0, 0, 0, 0)
    // Used until the compositor has told us the window's own rectangle.
    property size screen: Qt.size(0, 0)

    property real wx: 0
    property real wy: 0
    property real ws: 1
    property real wr: 0
    property real wo: 1

    readonly property bool active: appId !== ""

    // Which window the shell holds and when it lets go: a window left held
    // takes no touches and blocks Back, so this is the first place to look.
    readonly property alias logCategory: liveLog
    LoggingCategory {
        id: liveLog
        name: "wild.shell.live"
    }
    readonly property bool animating: anim.running || throwing

    function geometryFor(id) {
        const g = WindowControl.geometry(id)
        if (g.width > 0 && g.height > 0) return g
        return Qt.rect(0, 0, screen.width, screen.height)
    }

    function take(id, aboveWindow, syncWindow) {
        stopMotion()
        if (active && appId !== id) release()
        const fresh = !active
        console.info(liveLog, "take", id, fresh ? "fresh" : "from where it is")
        appId = id
        above = aboveWindow
        sync = syncWindow
        geo = geometryFor(id)
        if (fresh) {
            wx = geo.x; wy = geo.y; ws = 1; wr = 0; wo = 1
        }
        placed = false
        schedule()
    }

    // The finger moves it. Each move also updates the window's speed, per
    // channel, smoothed over about three moves, for throwTo().
    function set(x, y, s, r, o) {
        stopMotion()
        const now = Date.now()
        const dt = (now - _setAt) / 1000
        const vs = [x - wx, y - wy, s - ws, r - wr]
        if (_setAt > 0 && dt > 0 && dt < 0.1) {
            for (let i = 0; i < 4; i++) _speed[i] = _speed[i] * 0.4 + vs[i] / dt * 0.6
        } else {
            _speed = [0, 0, 0, 0]
        }
        _setAt = now
        wx = x; wy = y; ws = s; wr = r; wo = o
    }
    property var _speed: [0, 0, 0, 0]
    property real _setAt: 0

    function stopMotion() {
        anim.stop()
        fade.stop()
        for (const sp of springs) sp.stop()
        throwing = false
    }

    // The finger lets go: on to the target at the speed the window had, on
    // springs (Motion.spatialDefault), so the move carries on from the
    // gesture without a seam. A fixed-time curve starts from a standstill:
    // the window stopped for a moment at every release and then set off
    // again, which made every gesture feel unfinished. Opacity, which the
    // finger never moves, fades over its usual time.
    function throwTo(x, y, s, r, o, then) {
        stopMotion()
        const fresh = Date.now() - _setAt < 100
        const v = fresh ? _speed : [0, 0, 0, 0]
        _setAt = 0
        done = then || null
        throwing = true
        // A spring already at its goal settles without saying so, and one
        // under Remove animations says so at once: count only the ones
        // still moving once all are started.
        _left = springs.length + 1
        const goals = [x, y, s, r]
        const now = [wx, wy, ws, wr]
        for (let i = 0; i < springs.length; i++) {
            springs[i].jump(now[i])
            springs[i].release(goals[i], v[i])
        }
        if (o !== wo) {
            fade.to = o
            // Done before the springs are: the window is handed back when
            // they settle, and must have faded by then.
            fade.duration = Math.min(Theme.fadeMs, 220)
            fade.start()
        }
        _left = springs.filter(sp => sp.running).length + 1
        _springSettled()
    }
    property bool throwing: false
    property int _left: 0
    function _springSettled() {
        if (!throwing || --_left > 0) return
        throwing = false
        const then = done
        done = null
        if (then) then()
    }
    readonly property var springs: [sx, sy, ss, sr]
    Spring { id: sx; precision: 0.5; onValueChanged: if (live.throwing) live.wx = value; onSettled: live._springSettled() }
    Spring { id: sy; precision: 0.5; onValueChanged: if (live.throwing) live.wy = value; onSettled: live._springSettled() }
    Spring { id: ss; precision: 0.001; onValueChanged: if (live.throwing) live.ws = value; onSettled: live._springSettled() }
    Spring { id: sr; precision: 0.5; onValueChanged: if (live.throwing) live.wr = value; onSettled: live._springSettled() }
    NumberAnimation { id: fade; target: live; property: "wo"; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }

    // Where the window's own rectangle would sit scaled by s about the
    // point (ox, oy): the top-left to pass to set() or moveTo().
    function scaledAbout(ox, oy, s) {
        return Qt.point(ox * (1 - s) + geo.x * s, oy * (1 - s) + geo.y * s)
    }

    property var done: null
    function moveTo(x, y, s, r, o, ms, then) {
        stopMotion()
        ax.to = x; ay.to = y; asc.to = s; ar.to = r; ao.to = o
        for (const a of [ax, ay, asc, ar]) a.duration = ms
        ao.duration = Math.min(ms, Theme.fadeMs)
        done = then || null
        anim.start()
    }

    function release() {
        stopMotion()
        if (!active) return
        console.info(liveLog, "release", appId)
        WindowControl.reset(appId)
        WindowControl.commit(null)
        appId = ""
        done = null
    }

    // Stops moving the window without handing it back, so another part of
    // the shell can carry on from where it is now (recent apps, taking it
    // from the swipe that brought them).
    function forget() {
        stopMotion()
        console.info(liveLog, "forget", appId)
        appId = ""
        done = null
    }

    property bool placed: false
    property bool pending: false
    function schedule() {
        if (!active || pending) return
        pending = true
        Qt.callLater(push)
    }
    function push() {
        pending = false
        if (!active) return
        WindowControl.setWindow(appId, wx, wy, ws, wr, wo)
        if (!placed) {
            WindowControl.setVisible(appId, true)
            WindowControl.placeAbove(appId, above)
            placed = true
        }
        WindowControl.commit(sync)
    }
    onWxChanged: schedule()
    onWyChanged: schedule()
    onWsChanged: schedule()
    onWrChanged: schedule()
    onWoChanged: schedule()

    Connections {
        target: WindowControl
        function onGeometryChanged(id) { if (id === live.appId) live.geo = live.geometryFor(id) }
    }

    ParallelAnimation {
        id: anim
        NumberAnimation { id: ax; target: live; property: "wx"; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        NumberAnimation { id: ay; target: live; property: "wy"; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        NumberAnimation { id: asc; target: live; property: "ws"; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        NumberAnimation { id: ar; target: live; property: "wr"; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        NumberAnimation { id: ao; target: live; property: "wo"; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        onFinished: {
            const then = live.done
            live.done = null
            if (then) then()
        }
    }
}
