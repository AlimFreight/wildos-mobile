import QtQuick
import Wild.Ui

// One of the place card's four actions: App info's 72 point action tile
// with a Maps icon. The first (Directions) is the accent gradient, the
// boards' one primary action per screen.
Item {
    id: action
    property string text
    property string path
    property bool primary: false
    property bool filled: false
    signal clicked()

    height: Theme.u(72)
    opacity: enabled ? 1 : 0.4
    Accessible.role: Accessible.Button
    Accessible.name: text

    readonly property color fg: primary ? Theme.accentInk : Theme.textPrimary

    AccentFill {
        anchors.fill: parent
        visible: action.primary
        radius: Theme.u(Theme.radiusTile)
    }
    Rectangle {
        anchors.fill: parent
        visible: !action.primary
        radius: Theme.u(Theme.radiusTile)
        color: Theme.surface1
        border.color: Theme.border
        border.width: 1
    }
    Column {
        anchors.centerIn: parent
        spacing: Theme.u(6)
        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            path: action.path
            size: 22
            color: action.fg
            filled: action.filled
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: action.text
            size: Theme.typeLabel
            weight: 600
            color: action.fg
        }
    }
    Pressable {
        anchors.fill: parent
        radius: Theme.u(Theme.radiusTile)
        onClicked: action.clicked()
    }
}
