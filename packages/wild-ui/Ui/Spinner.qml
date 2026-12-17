import QtQuick
import QtQuick.Shapes

// Something is being looked for or worked on: an accent arc that turns and
// breathes, as the pull-to-refresh spinner does (RefreshControl). It only
// runs while it is visible, so it costs nothing on a page that has moved on.
//
//   Spinner { running: Network.scanning }
Item {
    id: spinner
    property bool running: true
    property real size: Theme.u(20)
    property color color: Theme.accentStrong

    implicitWidth: size
    implicitHeight: size
    visible: running
    opacity: running ? 1 : 0

    Shape {
        id: arc
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        property real sweep: 40
        ShapePath {
            strokeColor: spinner.color
            strokeWidth: Math.max(1.5, spinner.size * 0.12)
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: arc.width / 2
                centerY: arc.height / 2
                radiusX: arc.width / 2 - Theme.u(2)
                radiusY: radiusX
                startAngle: -90
                sweepAngle: arc.sweep
            }
        }
        // The turn runs on the render thread.
        RotationAnimator on rotation {
            running: spinner.visible && spinner.running
            from: 0
            to: 360
            duration: 900
            loops: Animation.Infinite
        }
        SequentialAnimation on sweep {
            running: spinner.visible && spinner.running
            loops: Animation.Infinite
            NumberAnimation { to: 270; duration: 650; easing.type: Easing.InOutCubic }
            NumberAnimation { to: 40; duration: 650; easing.type: Easing.InOutCubic }
        }
    }
}
