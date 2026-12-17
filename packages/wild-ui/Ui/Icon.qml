import QtQuick
import QtQuick.Shapes

// A line icon from the boards, drawn from SVG path data on a 24 unit grid.
// Set name (a key of Icons) or path. size is in design points.
Item {
    id: icon
    property string name
    property string path: name.length > 0 && Icons[name] !== undefined ? Icons[name] : ""
    property real size: 24
    // The brief's line rule: 1.8 at 20 points and up, 2.0 below.
    property real strokeWidth: Theme.iconStroke(size)
    property color color: Theme.textPrimary
    property bool filled: false

    implicitWidth: Theme.u(size)
    implicitHeight: Theme.u(size)

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        transform: Scale { xScale: icon.width / 24; yScale: icon.height / 24 }
        ShapePath {
            strokeColor: icon.filled ? "transparent" : icon.color
            // The stroke is scaled with the shape, so it stays in grid units.
            strokeWidth: icon.strokeWidth
            fillColor: icon.filled ? icon.color : "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: icon.path }
        }
    }
}
