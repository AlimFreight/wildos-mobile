import QtQuick

// A rounded shape filled with the accent, flat: the design has no gradients
// on buttons, tiles, switches, sliders or icons. color1, color2 and midStop
// are left from the gradient days so apps that still set them load.
Rectangle {
    id: fill
    property color color0: Theme.accent
    property color color1: color0
    property color color2: color0
    property real midStop: Theme.accentMid
    radius: height / 2
    color: color0
    antialiasing: true
}
