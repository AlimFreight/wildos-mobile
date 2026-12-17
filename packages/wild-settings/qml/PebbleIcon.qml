import QtQuick
import QtQuick.Shapes

// One of the sample app icons in a given look and shape, drawn from the
// board's paths.
Item {
    id: icon
    property string app: "messages"
    property string look: "colour"
    property string shape: "natural"
    property real hue: 22
    // Draw only the bubble glyph (the look tiles' preview).
    property bool bubbleOnly: false
    property var colourOverride

    readonly property var col: colourOverride !== undefined ? colourOverride : Pebbles.colours(app, look, hue)
    readonly property var layers: bubbleOnly ? [Pebbles.apps.messages.layers[0]] : Pebbles.apps[app].layers

    function paint(name) { return name === "ac" ? col.ac : col.fg }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        transform: Scale { xScale: icon.width / 64; yScale: icon.height / 64 }
        ShapePath {
            strokeColor: "transparent"
            fillColor: icon.col.bg
            PathSvg { path: Pebbles.shapePath(icon.app, icon.shape) }
        }
    }

    Repeater {
        model: icon.layers
        delegate: Shape {
            required property var modelData
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            opacity: modelData.o !== undefined ? modelData.o : 1
            transform: [
                Scale { xScale: (modelData.s || 1); yScale: (modelData.s || 1) },
                Translate { x: modelData.tx || 0; y: modelData.ty || 0 },
                Scale { xScale: icon.width / 64; yScale: icon.height / 64 }
            ]
            ShapePath {
                strokeColor: modelData.stroke ? icon.paint(modelData.stroke) : "transparent"
                strokeWidth: modelData.w || 0
                fillColor: modelData.fill ? icon.paint(modelData.fill) : "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: modelData.d }
            }
        }
    }
}
