import QtQuick
import Wild.Ui

// A bare 44 point icon button for toolbars and the player: no circle, just
// the icon and the shared press wash.
Item {
    id: button
    property string path
    property string name
    property real iconSize: 24
    property real stroke: 1.8
    property bool filled: false
    property color color: Theme.textPrimary
    property string label
    signal clicked()

    width: Theme.u(44)
    height: Theme.u(44)
    opacity: enabled ? 1 : 0.35
    Accessible.role: Accessible.Button
    Accessible.name: label

    Icon {
        anchors.centerIn: parent
        path: button.path.length > 0 ? button.path : (button.name.length > 0 && Icons[button.name] !== undefined ? Icons[button.name] : "")
        size: button.iconSize
        strokeWidth: button.filled ? 0 : button.stroke
        filled: button.filled
        color: button.color
    }
    Pressable {
        anchors.fill: parent
        radius: width / 2
        onClicked: button.clicked()
    }
}
