import QtQuick

// One of the 72 point action buttons in a row (App info: Open, Stop,
// Uninstall). Put three in a Row and give each a third of the width.
Rectangle {
    id: tile
    property string text
    property string icon
    property bool destructive: false
    signal clicked()

    implicitHeight: Theme.u(72)
    height: implicitHeight
    radius: Theme.u(Theme.radiusTile)
    color: Theme.card
    opacity: enabled ? 1 : 0.4
    Accessible.role: Accessible.Button
    Accessible.name: text

    readonly property color fg: destructive ? Theme.textDestructive : Theme.textPrimary

    Column {
        anchors.centerIn: parent
        spacing: Theme.u(6)
        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: tile.icon
            size: 22
            color: tile.fg
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: tile.text
            size: Theme.typeLabel
            weight: 600
            color: tile.fg
        }
    }

    Pressable {
        scaleTarget: tile
        anchors.fill: parent
        radius: parent.radius
        onClicked: tile.clicked()
    }
}
