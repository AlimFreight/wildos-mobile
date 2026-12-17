import QtQuick
import QtQuick.Shapes
import Wild.Ui

// The loading arc from RefreshControl, on its own: a quarter of a circle in
// the accent colour turning on a #2f3033 ring.
Item {
    id: spinner
    property real size: 28
    property bool running: true
    width: Theme.u(size)
    height: width
    visible: running

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Theme.border
            strokeWidth: Theme.u(3)
            fillColor: "transparent"
            PathAngleArc {
                centerX: spinner.width / 2; centerY: spinner.height / 2
                radiusX: spinner.width / 2 - Theme.u(2); radiusY: radiusX
                startAngle: 0; sweepAngle: 360
            }
        }
        ShapePath {
            strokeColor: Theme.accent
            strokeWidth: Theme.u(3)
            capStyle: ShapePath.RoundCap
            fillColor: "transparent"
            PathAngleArc {
                centerX: spinner.width / 2; centerY: spinner.height / 2
                radiusX: spinner.width / 2 - Theme.u(2); radiusY: radiusX
                startAngle: -90; sweepAngle: 90
            }
        }
        RotationAnimator on rotation {
            from: 0; to: 360
            duration: 900
            loops: Animation.Infinite
            running: spinner.running && spinner.visible
        }
    }
}
