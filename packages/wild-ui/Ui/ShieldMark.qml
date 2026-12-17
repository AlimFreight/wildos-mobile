import QtQuick
import QtQuick.Shapes

// The filled protection shield with a dark tick, from the Settings chip and
// the Privacy status card.
Item {
    id: mark
    property real size: 22
    property color color: Theme.shield
    property bool tick: true

    implicitWidth: Theme.u(size)
    implicitHeight: Theme.u(size)

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        transform: Scale { xScale: mark.width / 24; yScale: mark.height / 24 }
        ShapePath {
            strokeColor: "transparent"
            fillColor: mark.color
            PathSvg { path: Icons.shield }
        }
        ShapePath {
            strokeColor: mark.tick ? Theme.textOnLight : "transparent"
            strokeWidth: 2.2
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: Icons.shieldCheck }
        }
    }
}
