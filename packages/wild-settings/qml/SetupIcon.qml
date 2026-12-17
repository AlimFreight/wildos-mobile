import QtQuick
import Wild.Ui

// A line icon straight from the setup boards: their 24 unit SVG paths,
// stroked, so each glyph matches the board without a new icon in Wild.Ui.
Image {
    property string paths: ""
    property real size: 22
    property color color: "#ffffff"
    property real stroke: 1.8
    // Some board glyphs are drawn in their own box (the Wi-Fi fan's 16x12).
    property string viewBox: "0 0 24 24"
    property real aspect: 1

    width: Theme.u(size)
    height: Theme.u(size * aspect)
    sourceSize: Qt.size(width * 2, height * 2)
    fillMode: Image.PreserveAspectFit
    source: "data:image/svg+xml;utf8," + encodeURIComponent(
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="' + viewBox + '" fill="none" stroke="rgb('
        + Math.round(color.r * 255) + ',' + Math.round(color.g * 255) + ',' + Math.round(color.b * 255)
        + ')" stroke-opacity="' + color.a + '" stroke-width="' + stroke
        + '" stroke-linecap="round" stroke-linejoin="round">' + paths + '</svg>')
}
