import QtQuick
import QtQuick.Shapes
import Wild.Ui

// "Go to home screen": the unlock screen's timeline (1.7 s) from the All set
// board. The screen goes black, the W lights up in a black cover, the cover
// zooms through the W 140 times over and the wallpaper settles from 118%
// behind it. Times are the board's keyframe percentages of 1.7 s.
Item {
    id: reveal
    property string wallpaper: "ember"
    property real t: 0
    signal finished()

    anchors.fill: parent
    z: 30
    visible: running.running || t > 0

    function start() { t = 0; running.restart() }
    NumberAnimation {
        id: running
        target: reveal; property: "t"; from: 0; to: 1; duration: 1700
        onFinished: reveal.finished()
    }

    function ease(x1, y1, x2, y2, u) {
        let lo = 0, hi = 1, s = u
        for (let i = 0; i < 24; i++) {
            s = (lo + hi) / 2
            const x = 3 * (1 - s) * (1 - s) * s * x1 + 3 * (1 - s) * s * s * x2 + s * s * s
            if (x < u) lo = s; else hi = s
        }
        return 3 * (1 - s) * (1 - s) * s * y1 + 3 * (1 - s) * s * s * y2 + s * s * s
    }
    // One keyframe stretch: from a to b (fractions of the 1.7 s), eased with
    // the board's cubic-bezier(.4,0,.2,1) unless another curve is given.
    function span(a, b, from, to, curve) {
        if (t <= a) return from
        if (t >= b) return to
        const c = curve || [0.4, 0, 0.2, 1]
        return from + (to - from) * ease(c[0], c[1], c[2], c[3], (t - a) / (b - a))
    }

    // The board's 390 by 844 frame, its W 0.5 size at (148.59, 267.68) and
    // the zoom centred on (194.8, 288.7).
    readonly property real k: width / 390
    readonly property point centre: Qt.point(194.8 * k, 288.7 * k)

    RoundedImage {
        anchors.fill: parent
        source: Wallpapers.source(reveal.wallpaper)
        sourceSize: Qt.size(width, height)
        fillMode: Image.PreserveAspectCrop
        opacity: reveal.t > 0.28 ? 1 : 0
        transform: Scale {
            origin.x: reveal.centre.x
            origin.y: reveal.centre.y
            readonly property real s: reveal.span(0.28, 0.97, 1.18, 1, [0.3, 0, 0.2, 1])
            xScale: s
            yScale: s
        }
    }
    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: reveal.t > 0.30 ? 0 : reveal.span(0, 0.25, 0, 1)
    }
    Item {
        anchors.fill: parent
        transform: Scale {
            origin.x: reveal.centre.x
            origin.y: reveal.centre.y
            readonly property real s: reveal.span(0.45, 0.92, 1, 140, [0.55, 0, 0.75, 0.2])
            xScale: s
            yScale: s
        }
        Shape {
            anchors.fill: parent
            opacity: reveal.t > 0.28 ? 1 : 0
            ShapePath {
                strokeWidth: -1
                fillColor: "#000000"
                fillRule: ShapePath.OddEvenFill
                PathPolyline {
                    path: [Qt.point(-3000, -3000), Qt.point(4000, -3000), Qt.point(4000, 4000), Qt.point(-3000, 4000), Qt.point(-3000, -3000)]
                }
                PathPolyline { path: reveal.wPoints }
            }
        }
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            opacity: reveal.t < 0.30 ? reveal.span(0.14, 0.30, 0, 1) : reveal.span(0.47, 0.62, 1, 0)
            ShapePath {
                strokeWidth: -1
                fillGradient: LinearGradient {
                    x1: 0; y1: (267.68 + 0.5 * 17) * reveal.k
                    x2: 0; y2: (267.68 + 0.5 * 113) * reveal.k
                    GradientStop { position: 0; color: "#b4caff" }
                    GradientStop { position: 0.5; color: "#7d97ec" }
                    GradientStop { position: 1; color: "#f0a3ae" }
                }
                PathPolyline { path: reveal.wPoints }
            }
        }
    }
    // The diamond stays put while the W zooms, then lifts away.
    Shape {
        id: dia
        x: (148.59 + 0.5 * 135) * reveal.k
        y: (267.68 + 0.5 * 17) * reveal.k
        width: 13.5 * reveal.k
        height: 23 * reveal.k
        preferredRendererType: Shape.CurveRenderer
        opacity: reveal.t < 0.43 ? reveal.span(0.12, 0.24, 0, 1) : reveal.span(0.43, 0.56, 1, 0)
        readonly property real away: reveal.span(0.43, 0.56, 0, 1)
        transform: [
            Scale { origin.x: 6.75 * reveal.k; origin.y: 11.5 * reveal.k; xScale: 1 - 0.4 * dia.away; yScale: 1 - 0.4 * dia.away },
            Translate { x: 5 * reveal.k * dia.away; y: -5 * reveal.k * dia.away }
        ]
        ShapePath {
            strokeWidth: -1
            fillGradient: LinearGradient {
                x1: 0; y1: 0
                x2: 0; y2: 48 * reveal.k
                GradientStop { position: 0; color: "#b4caff" }
                GradientStop { position: 0.5; color: "#7d97ec" }
                GradientStop { position: 1; color: "#f0a3ae" }
            }
            PathPolyline {
                path: [Qt.point(6.75 * reveal.k, 0), Qt.point(13.5 * reveal.k, 11.5 * reveal.k),
                       Qt.point(6.75 * reveal.k, 23 * reveal.k), Qt.point(0, 11.5 * reveal.k), Qt.point(6.75 * reveal.k, 0)]
            }
        }
    }

    readonly property var wPoints: [[37, 17], [50.34, 40], [64.75, 64.84], [79.16, 40], [92.5, 17], [105.84, 40],
                                    [134.26, 89], [120.76, 112.28], [92.5, 63.55], [64.91, 111.12], [23.66, 40], [37, 17]]
        .map(p => Qt.point((148.59 + 0.5 * p[0]) * k, (267.68 + 0.5 * p[1]) * k))
}
