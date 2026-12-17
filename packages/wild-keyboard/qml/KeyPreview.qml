import QtQuick
import QtQuick.Shapes
import Wild.Ui
import WildKeyboard

// The bubble that rises from a pressed letter so the finger does not hide
// it: the key's own shape, widened above the key and joined to it by a
// curved neck, kept inside the screen at the edges.
Item {
    id: preview
    property var key: null
    property string text: ""
    property real s: 1
    property real panelWidth: 390

    readonly property real bubbleWidth: key ? key.w + 20 : 53
    readonly property real bodyHeight: 44
    readonly property real neck: 10
    readonly property real total: bodyHeight + neck + (key ? key.h : 44)
    // Bubble's left edge in design points, clamped to the panel.
    readonly property real bubbleLeft: key ? Math.max(1, Math.min(panelWidth - 1 - bubbleWidth, key.x - 10)) : 0

    visible: key !== null
    x: Math.round(bubbleLeft * s)
    y: key ? Math.round((key.y + key.h - total) * s) : 0
    width: Math.round(bubbleWidth * s)
    height: Math.round(total * s)

    Shape {
        id: shape
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        transform: Scale { xScale: preview.s; yScale: preview.s }
        ShapePath {
            strokeColor: "transparent"
            fillColor: KeyColours.fn
            PathSvg { path: preview.key ? preview.outline() : "" }
        }
    }

    Text {
        x: 0
        width: parent.width
        y: Math.round(4 * preview.s)
        height: Math.round(preview.bodyHeight * preview.s)
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: preview.text
        color: Theme.textPrimary
        font.family: Theme.fontUi
        font.pixelSize: Math.round(32 * preview.s)
        renderType: Text.QtRendering
    }

    function outline() {
        var W = bubbleWidth, B = bodyHeight, n = neck, T = total
        var dl = key.x - bubbleLeft            // stem's left edge inside the bubble
        var dr = dl + key.w              // stem's right edge
        var r = 10, rk = 8
        function p(x, y) { return x.toFixed(2) + "," + y.toFixed(2) }
        return "M" + p(r, 0)
             + " L" + p(W - r, 0) + " Q" + p(W, 0) + " " + p(W, r)
             + " L" + p(W, B) + " C" + p(W, B + n * 0.6) + " " + p(dr, B + n * 0.4) + " " + p(dr, B + n)
             + " L" + p(dr, T - rk) + " Q" + p(dr, T) + " " + p(dr - rk, T)
             + " L" + p(dl + rk, T) + " Q" + p(dl, T) + " " + p(dl, T - rk)
             + " L" + p(dl, B + n) + " C" + p(dl, B + n * 0.4) + " " + p(0, B + n * 0.6) + " " + p(0, B)
             + " L" + p(0, r) + " Q" + p(0, 0) + " " + p(r, 0) + " Z"
    }
}
