import QtQuick
import QtQuick.Shapes
import Wild.Ui

// The W and its diamond in the brand gradient, in the boards' 150 unit box
// (viewBox 18 -10.5 150 150). `draw` runs the Hello board's start: the
// outline draws in over 1.4 s from 0.2 s, the fill comes in over 0.5 s at
// 1.4 s and the diamond pops in at 1.6 s.
Item {
    id: mark
    property real size: 120
    property bool draw: false
    property real line: 0
    property real fill: draw ? 0 : 1
    property real dia: draw ? 0 : 1

    width: Theme.u(size)
    height: width

    readonly property var w: [[37, 17], [50.34, 40], [64.75, 64.84], [79.16, 40], [92.5, 17], [105.84, 40],
                              [134.26, 89], [120.76, 112.28], [92.5, 63.55], [64.91, 111.12], [23.66, 40], [37, 17]]
    readonly property real k: width / 150

    function bezier(x1, y1, x2, y2, t) {
        // Solves the CSS cubic-bezier timing curve for time t.
        let lo = 0, hi = 1, s = t
        for (let i = 0; i < 24; i++) {
            s = (lo + hi) / 2
            const x = 3 * (1 - s) * (1 - s) * s * x1 + 3 * (1 - s) * s * s * x2 + s * s * s
            if (x < t) lo = s; else hi = s
        }
        return 3 * (1 - s) * (1 - s) * s * y1 + 3 * (1 - s) * s * s * y2 + s * s * s
    }

    SequentialAnimation {
        running: mark.draw && !Theme.reducedMotion
        PauseAnimation { duration: 200 }
        NumberAnimation { target: mark; property: "line"; from: 0; to: 1; duration: 1400 }
    }
    SequentialAnimation {
        running: mark.draw && !Theme.reducedMotion
        PauseAnimation { duration: 1400 }
        NumberAnimation { target: mark; property: "fill"; from: 0; to: 1; duration: 500; easing.type: Easing.InOutQuad }
    }
    SequentialAnimation {
        running: mark.draw && !Theme.reducedMotion
        PauseAnimation { duration: 1600 }
        NumberAnimation { target: mark; property: "dia"; from: 0; to: 1; duration: 450 }
    }
    Component.onCompleted: if (draw && Theme.reducedMotion) { line = 1; fill = 1; dia = 1 }

    // The outline, drawn along its length (the board's stroke-dashoffset).
    Canvas {
        anchors.fill: parent
        visible: mark.draw && mark.fill < 1
        property real p: mark.bezier(0.6, 0, 0.2, 1, mark.line)
        onPChanged: requestPaint()
        onPaint: {
            const c = getContext("2d")
            c.reset()
            c.scale(mark.k, mark.k)
            c.translate(-18, 10.5)
            const g = c.createLinearGradient(0, 17, 0, 113)
            g.addColorStop(0, "#b4caff")
            g.addColorStop(0.5, "#7d97ec")
            g.addColorStop(1, "#f0a3ae")
            c.strokeStyle = g
            c.lineWidth = 2.4
            c.lineJoin = "round"
            const pts = mark.w
            let total = 0
            for (let i = 1; i < pts.length; i++) total += Math.hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1])
            let left = total * p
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

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        opacity: mark.fill
        ShapePath {
            strokeWidth: -1
            fillGradient: LinearGradient {
                x1: 0; y1: (17 + 10.5) * mark.k
                x2: 0; y2: (113 + 10.5) * mark.k
                GradientStop { position: 0; color: "#b4caff" }
                GradientStop { position: 0.5; color: "#7d97ec" }
                GradientStop { position: 1; color: "#f0a3ae" }
            }
            PathPolyline { path: mark.w.map(p => Qt.point((p[0] - 18) * mark.k, (p[1] + 10.5) * mark.k)) }
        }
    }
    Shape {
        id: diamond
        x: (135 - 18) * mark.k
        y: (17 + 10.5) * mark.k
        width: 27 * mark.k
        height: 46 * mark.k
        preferredRendererType: Shape.CurveRenderer
        // The board's diaIn: from a fifth of its size turned 45 degrees,
        // overshooting a little on the way in.
        readonly property real t: mark.bezier(0.3, 1.4, 0.5, 1, mark.dia)
        opacity: Math.min(1, mark.dia * 2)
        scale: 0.2 + 0.8 * t
        rotation: -45 * (1 - t)
        ShapePath {
            strokeWidth: -1
            fillGradient: LinearGradient {
                x1: 0; y1: 0
                x2: 0; y2: 96 * mark.k
                GradientStop { position: 0; color: "#b4caff" }
                GradientStop { position: 0.5; color: "#7d97ec" }
                GradientStop { position: 1; color: "#f0a3ae" }
            }
            PathPolyline {
                path: [Qt.point(13.5 * mark.k, 0), Qt.point(27 * mark.k, 23 * mark.k),
                       Qt.point(13.5 * mark.k, 46 * mark.k), Qt.point(0, 23 * mark.k), Qt.point(13.5 * mark.k, 0)]
            }
        }
    }
}
