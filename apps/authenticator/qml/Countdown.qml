import QtQuick
import QtQuick.Shapes
import Wild.Ui

// How long the code has left: a ring that empties once per period, moved
// once a second (not animated, so an idle list draws one frame a second).
Item {
    id: ring
    property int period: 30
    property real now: 0
    readonly property real remaining: period - (now % period)
    readonly property bool ending: remaining <= 5

    implicitWidth: Theme.u(28)
    implicitHeight: implicitWidth
    Accessible.role: Accessible.ProgressBar
    Accessible.name: qsTr("%n seconds left", "", Math.ceil(remaining))

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Theme.surface3
            strokeWidth: Theme.u(3)
            fillColor: "transparent"
            PathAngleArc {
                centerX: ring.width / 2; centerY: ring.height / 2
                radiusX: ring.width / 2 - Theme.u(2); radiusY: radiusX
                startAngle: 0; sweepAngle: 360
            }
        }
        ShapePath {
            strokeColor: ring.ending ? Theme.textDestructive : Theme.accent
            strokeWidth: Theme.u(3)
            capStyle: ShapePath.RoundCap
            fillColor: "transparent"
            PathAngleArc {
                centerX: ring.width / 2; centerY: ring.height / 2
                radiusX: ring.width / 2 - Theme.u(2); radiusY: radiusX
                startAngle: -90
                sweepAngle: 360 * ring.remaining / ring.period
            }
        }
    }
}
