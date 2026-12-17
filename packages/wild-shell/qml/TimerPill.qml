import QtQuick
import QtQuick.Shapes
import WildShell

// A running timer at the foot of home (Home board): progress ring, name,
// time left.
Rectangle {
    id: pill
    property string name
    property string remaining
    property real progress: 0

    height: Theme.u(46)
    width: row.width + Theme.u(8) + Theme.u(16)
    radius: Theme.radiusControl
    color: Theme.surface1

    Row {
        id: row
        x: Theme.u(8)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(10)

        Shape {
            width: Theme.u(32)
            height: width
            anchors.verticalCenter: parent.verticalCenter
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Theme.track
                strokeWidth: Theme.u(4)
                fillColor: "transparent"
                PathAngleArc { centerX: Theme.u(16); centerY: Theme.u(16); radiusX: Theme.u(13); radiusY: Theme.u(13); startAngle: 0; sweepAngle: 360 }
            }
            ShapePath {
                strokeColor: Theme.accent
                strokeWidth: Theme.u(4)
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc { centerX: Theme.u(16); centerY: Theme.u(16); radiusX: Theme.u(13); radiusY: Theme.u(13); startAngle: -90; sweepAngle: 360 * pill.progress }
            }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: pill.name
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(15)
            font.weight: Theme.weight(Font.Medium)
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: pill.remaining
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(17)
            font.weight: Theme.weight(Font.DemiBold)
            font.features: { "tnum": 1 }
        }
    }
}
