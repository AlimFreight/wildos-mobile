import QtQuick
import WildShell
import QtQuick.Shapes

// A line glyph drawn from SVG path data on a 24 unit grid.
Item {
    id: glyph
    property string path
    property real size: Theme.u(24)
    // The brief's line rule by design size: 1.8 at 20 points and up, 2.0
    // below. size is in pixels here, so it is taken back to points.
    property real strokeWidth: Theme.iconStroke(size / Theme.scale)
    property color color: Theme.textPrimary
    property bool filled: false

    implicitWidth: size
    implicitHeight: size

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        transform: Scale { xScale: glyph.size / 24; yScale: glyph.size / 24 }
        ShapePath {
            strokeColor: glyph.filled ? "transparent" : glyph.color
            strokeWidth: glyph.strokeWidth
            fillColor: glyph.filled ? glyph.color : "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: glyph.path }
        }
    }
}
