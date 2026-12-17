import QtQuick
import Wild.Ui

// The Updates step's Orbit ring, the same motion as Settings > Updates on
// the desktop: two short arcs breathe, spin and wobble while it checks
// (phase 1); they grow into a full ring and the track comes up (phase 2);
// the spin stops and a tick draws in (phase 3). Drawn in the board's 24
// unit box.
Item {
    id: orbit
    property int phase: 1
    // A failed check ends on the full ring without the tick.
    property bool success: true
    property real size: 132
    width: Theme.u(size)
    height: width

    readonly property bool still: Theme.reducedMotion || phase === 3
    property real spin: 0
    property real clock: 0
    property real arc: Theme.reducedMotion ? 6 : 4
    property real track: 0.18
    property real tick: 0

    FrameAnimation {
        running: orbit.visible && !orbit.still
        onTriggered: {
            orbit.clock += frameTime
            orbit.spin = (orbit.spin + frameTime * 360 / (orbit.phase >= 2 ? 2.6 : 1.9)) % 360
            if (orbit.phase === 1 && !Theme.reducedMotion) {
                // upBreath, 1.5 s each way, eased in and out.
                const u = (orbit.clock % 3) / 1.5
                const f = u <= 1 ? u : 2 - u
                orbit.arc = 3.2 + 4.8 * (0.5 - Math.cos(Math.PI * f) / 2)
            }
            canvas.requestPaint()
        }
    }
    readonly property real wobble: {
        const u = (clock % 3) / 1.5
        const f = u <= 1 ? u : 2 - u
        return -24 + 48 * (0.5 - Math.cos(Math.PI * f) / 2)
    }

    onPhaseChanged: {
        if (phase >= 2) { grow.restart(); trackUp.restart() }
        if (phase === 3 && success) tickIn.restart()
        if (phase === 1) { grow.stop(); arc = Theme.reducedMotion ? 6 : 4; track = 0.18; tick = 0; tickIn.stop() }
        canvas.requestPaint()
    }
    NumberAnimation {
        id: grow
        target: orbit; property: "arc"; to: 27.1
        duration: Theme.ms(1000)
        easing.type: Easing.Bezier; easing.bezierCurve: [0.3, 0, 0.2, 1, 1, 1]
    }
    SequentialAnimation {
        id: trackUp
        PauseAnimation { duration: Theme.ms(600) }
        NumberAnimation { target: orbit; property: "track"; to: 1; duration: Theme.ms(500) }
    }
    SequentialAnimation {
        id: tickIn
        PauseAnimation { duration: Theme.ms(100) }
        NumberAnimation {
            target: orbit; property: "tick"; to: 1; duration: Theme.ms(450)
            easing.type: Easing.Bezier; easing.bezierCurve: [0.2, 0.8, 0.3, 1, 1, 1]
        }
    }
    onArcChanged: canvas.requestPaint()
    onTrackChanged: canvas.requestPaint()
    onTickChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            const c = getContext("2d")
            c.reset()
            c.scale(width / 24, height / 24)
            c.strokeStyle = "#ffffff"
            c.lineWidth = 1.8
            c.lineCap = "round"
            c.lineJoin = "round"
            const r = 8.6
            c.globalAlpha = orbit.track
            c.beginPath()
            c.arc(12, 12, r, 0, 2 * Math.PI)
            c.stroke()
            c.globalAlpha = 1
            const turn = (orbit.spin + (orbit.still && orbit.phase !== 3 ? 0 : orbit.wobble)) * Math.PI / 180
            const len = orbit.arc / r
            for (const start of [0, Math.PI]) {
                c.beginPath()
                c.arc(12, 12, r, turn + start, turn + start + len)
                c.stroke()
            }
            if (orbit.tick > 0) {
                const pts = [[5.5, 12.6], [10, 17], [18.5, 7.6]].map(p => [12 + 0.62 * (p[0] - 12), 12 + 0.62 * (p[1] - 12)])
                let total = 0
                for (let i = 1; i < pts.length; i++) total += Math.hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1])
                let left = total * orbit.tick
                c.lineWidth = 1.8 * 0.62
                c.beginPath()
                c.moveTo(pts[0][0], pts[0][1])
                for (let i = 1; i < pts.length && left > 0; i++) {
                    const d = Math.hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1])
                    const f = Math.min(1, left / d)
                    c.lineTo(pts[i - 1][0] + (pts[i][0] - pts[i - 1][0]) * f, pts[i - 1][1] + (pts[i][1] - pts[i - 1][1]) * f)
                    left -= d
                }
                c.stroke()
            }
        }
    }
}
