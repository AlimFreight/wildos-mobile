import QtQuick
import Wild.Ui

// One calculator key: a rounded square like the dialler's keys (the corner
// follows the key's size, Theme.shapeRadius; 0 is the same shape, wider),
// the accent for = and a lighter fill for the operators. No outline.
Item {
    id: key
    readonly property real corner: Theme.u(Theme.shapeRadius(Math.min(width, height) / Theme.scale))
    property string label
    property string kind: "digit" // digit, op, fn, equals
    property bool wide: false
    signal pressed()

    Accessible.role: Accessible.Button
    Accessible.name: label

    Rectangle {
        anchors.fill: parent
        visible: key.kind !== "equals"
        radius: key.corner
        color: key.kind === "op" ? Theme.surface4 : key.kind === "fn" ? Theme.surface3 : Theme.surface2
    }
    AccentFill {
        anchors.fill: parent
        visible: key.kind === "equals"
        radius: key.corner
    }
    Label {
        anchors.centerIn: parent
        text: key.label
        size: key.kind === "digit" ? 30 : 28
        weight: key.kind === "digit" ? 400 : 500
        color: key.kind === "equals" ? Theme.accentInk : Theme.textPrimary
    }
    Pressable {
        anchors.fill: parent
        radius: key.corner
        washOpacity: 0.1
        onClicked: key.pressed()
    }
}
