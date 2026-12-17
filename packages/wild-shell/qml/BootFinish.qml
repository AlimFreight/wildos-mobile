import QtQuick
import QtQuick.Shapes
import WildShell

// The end of the start-up animation ("Boot splash" board, 59.5 to 84
// percent of its 14 s loop). Plymouth plays the start and holds the trace
// while the phone starts (D23); when the shell is up it picks up from
// there: the outline completes, the W fills and flashes, then the screen
// zooms through the W into the lock screen underneath.
//
// The W is drawn in the board's own coordinates (viewBox 18 -10.5 150 150
// in a 160pt box, 250pt from the top) and scaled to the screen.
Item {
    id: boot
    signal finished()

    readonly property string wPath: "M37 17 L50.34 40 L64.75 64.84 L79.16 40 L92.5 17 L105.84 40 L134.26 89 L120.76 112.28 L92.5 63.55 L64.91 111.12 L23.66 40Z"
    readonly property string diamondPath: "M148.5 17 L162 40 L148.5 63 L135 40Z"
    // Board points per viewBox unit, and where the viewBox origin sits.
    readonly property real k: Theme.u(160) / 150
    readonly property real ox: (width - Theme.u(160)) / 2 - 18 * k
    readonly property real oy: Theme.u(250) + 10.5 * k

    // Animated values, named after the board's keyframes.
    property real fillOpacity: 0.1
    property real baseOpacity: 1
    property real completeOffset: 441
    property real completeOpacity: 1
    property real flashOpacity: 0
    property real flashScale: 0.3
    property real diaScale: 1
    property real diaOpacity: 1
    property real diaShift: 0
    property real barOpacity: 1
    property real barFill: 0.78
    property bool covered: false
    property real zoom: 1

    function ms(percent) { return Math.round(percent / 100 * 14000) }
    readonly property var zoomCurve: [0.55, 0, 0.75, 0.2, 1, 1]
    readonly property var easeCurve: [0.4, 0, 0.2, 1, 1, 1]

    // With reduced motion it stays on its first frame, the one the boot
    // splash and the compositor ended on, and Main.qml takes it away.
    Component.onCompleted: if (!Theme.reducedMotion) timeline.start()

    // Black until the cover takes over; then only the cover is black.
    Rectangle {
        anchors.fill: parent
        color: "#000000"
        visible: !boot.covered
    }

    Item {
        id: art
        visible: !boot.covered
        x: boot.ox
        y: boot.oy
        transform: Scale { xScale: boot.k; yScale: boot.k }

        Shape {
            preferredRendererType: Shape.CurveRenderer
            opacity: boot.fillOpacity
            ShapePath {
                strokeColor: "transparent"
                strokeWidth: 0
                fillGradient: LinearGradient {
                    x1: 0; y1: 17; x2: 0; y2: 113
                    GradientStop { position: 0; color: "#b4caff" }
                    GradientStop { position: 0.5; color: "#7d97ec" }
                    GradientStop { position: 1; color: "#f0a3ae" }
                }
                PathSvg { path: boot.wPath }
            }
        }
        Shape {
            preferredRendererType: Shape.CurveRenderer
            opacity: boot.baseOpacity
            ShapePath {
                strokeColor: Qt.rgba(201 / 255, 216 / 255, 1, 0.22)
                strokeWidth: 0.9
                fillColor: "transparent"
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: boot.wPath }
            }
        }
        // The outline completing all the way round.
        Shape {
            preferredRendererType: Shape.CurveRenderer
            opacity: boot.completeOpacity
            ShapePath {
                strokeColor: "#eef2ff"
                strokeWidth: 1.3
                fillColor: "transparent"
                joinStyle: ShapePath.RoundJoin
                strokeStyle: ShapePath.DashLine
                dashPattern: [441 / 1.3, 441 / 1.3]
                dashOffset: boot.completeOffset / 1.3
                PathSvg { path: boot.wPath }
            }
        }
        Shape {
            x: 148.5 - 34
            y: 40 - 34
            width: 68
            height: 68
            opacity: boot.flashOpacity
            scale: boot.flashScale
            ShapePath {
                strokeColor: "transparent"
                strokeWidth: 0
                fillGradient: RadialGradient {
                    centerX: 34; centerY: 34; centerRadius: 34
                    focalX: 34; focalY: 34
                    GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0.95) }
                    GradientStop { position: 0.45; color: Qt.rgba(185 / 255, 207 / 255, 1, 0.4) }
                    GradientStop { position: 1; color: Qt.rgba(185 / 255, 207 / 255, 1, 0) }
                }
                PathAngleArc { centerX: 34; centerY: 34; radiusX: 34; radiusY: 34; startAngle: 0; sweepAngle: 360 }
            }
        }
        Shape {
            x: 135 + boot.diaShift
            y: 17 - boot.diaShift
            width: 27
            height: 46
            opacity: boot.diaOpacity
            scale: boot.diaScale
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: "transparent"
                strokeWidth: 0
                fillGradient: LinearGradient {
                    x1: 0; y1: 0; x2: 0; y2: 96
                    GradientStop { position: 0; color: "#b4caff" }
                    GradientStop { position: 0.5; color: "#7d97ec" }
                    GradientStop { position: 1; color: "#f0a3ae" }
                }
                PathSvg { path: "M13.5 0 L27 23 L13.5 46 L0 23Z" }
            }
        }
    }

    // The progress bar under the W: 150 x 5, 36pt below the 160pt box.
    Rectangle {
        visible: !boot.covered
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.u(250 + 160 + 24 + 36)
        width: Theme.u(150)
        height: Theme.u(5)
        radius: Theme.u(3)
        color: "#3a3b40"
        opacity: boot.barOpacity
        Rectangle {
            width: parent.width * boot.barFill
            height: parent.height
            radius: parent.radius
            color: "#ffffff"
        }
    }

    // Black everywhere but the W, which grows until the lock screen shows
    // through it.
    Shape {
        visible: boot.covered
        x: boot.ox
        y: boot.oy
        transform: [
            Scale { origin.x: 92.5; origin.y: 42; xScale: boot.zoom; yScale: boot.zoom },
            Scale { xScale: boot.k; yScale: boot.k }
        ]
        ShapePath {
            strokeColor: "transparent"
            strokeWidth: 0
            fillColor: "#000000"
            fillRule: ShapePath.OddEvenFill
            PathSvg { path: "M-3000 -3000 H4000 V4000 H-3000Z " + boot.wPath }
        }
    }

    // Times from the board's keyframes; zero is 59.5 percent.
    ParallelAnimation {
        id: timeline
        NumberAnimation { target: boot; property: "completeOffset"; to: 0; duration: boot.ms(6.5); easing.type: Easing.Bezier; easing.bezierCurve: [0.45, 0, 0.2, 1, 1, 1] }
        SequentialAnimation {
            PauseAnimation { duration: boot.ms(6.5) }
            NumberAnimation { target: boot; property: "completeOpacity"; to: 0; duration: boot.ms(4); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
        }
        SequentialAnimation {
            PauseAnimation { duration: boot.ms(1) }
            NumberAnimation { target: boot; property: "fillOpacity"; to: 1; duration: boot.ms(5.5); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
            PauseAnimation { duration: boot.ms(4) }
            NumberAnimation { target: boot; property: "fillOpacity"; to: 0; duration: boot.ms(3.6); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
        }
        SequentialAnimation {
            PauseAnimation { duration: boot.ms(1.5) }
            NumberAnimation { target: boot; property: "baseOpacity"; to: 0; duration: boot.ms(4); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
        }
        SequentialAnimation {
            PauseAnimation { duration: boot.ms(1.5) }
            NumberAnimation { target: boot; property: "barFill"; to: 1; duration: boot.ms(6) }
            PauseAnimation { duration: boot.ms(1) }
            NumberAnimation { target: boot; property: "barOpacity"; to: 0; duration: boot.ms(4); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
        }
        SequentialAnimation {
            PauseAnimation { duration: boot.ms(5.5) }
            PropertyAction { target: boot; property: "flashScale"; value: 0.3 }
            ParallelAnimation {
                NumberAnimation { target: boot; property: "flashOpacity"; to: 0.95; duration: boot.ms(2); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
                NumberAnimation { target: boot; property: "flashScale"; to: 1; duration: boot.ms(2); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
            }
            ParallelAnimation {
                NumberAnimation { target: boot; property: "flashOpacity"; to: 0; duration: boot.ms(6); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
                NumberAnimation { target: boot; property: "flashScale"; to: 1.9; duration: boot.ms(6); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
            }
        }
        SequentialAnimation {
            PauseAnimation { duration: boot.ms(2.5) }
            NumberAnimation { target: boot; property: "diaScale"; to: 1.35; duration: boot.ms(4.5); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
            NumberAnimation { target: boot; property: "diaScale"; to: 1; duration: boot.ms(2.5); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
            ParallelAnimation {
                NumberAnimation { target: boot; property: "diaOpacity"; to: 0; duration: boot.ms(4); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
                NumberAnimation { target: boot; property: "diaScale"; to: 0.6; duration: boot.ms(4); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
                NumberAnimation { target: boot; property: "diaShift"; to: 14; duration: boot.ms(4); easing.type: Easing.Bezier; easing.bezierCurve: boot.easeCurve }
            }
        }
        SequentialAnimation {
            PauseAnimation { duration: boot.ms(10.5) }
            PropertyAction { target: boot; property: "covered"; value: true }
            PauseAnimation { duration: boot.ms(3.6) }
            NumberAnimation { target: boot; property: "zoom"; to: 140; duration: boot.ms(10.4); easing.type: Easing.Bezier; easing.bezierCurve: boot.zoomCurve }
            ScriptAction { script: boot.finished() }
        }
    }
}
