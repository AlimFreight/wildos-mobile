import QtQuick
import WildShell

// A rounded rectangle filled with the accent, flat (the design has no
// gradients on controls). An optional 1px border sits on top.
Rectangle {
    property color borderColor: "transparent"
    color: Theme.accent
    border.color: borderColor
    border.width: borderColor.a > 0 ? 1 : 0
    antialiasing: true
}
