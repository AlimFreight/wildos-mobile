import QtQuick
import Wild.Ui

// The App info board's 72 point action tile (Wild.Ui's ActionTile), with a
// glyph of our own.
Rectangle {
    id: tile
    property string text
    property string path
    signal clicked()

    implicitHeight: Theme.u(72)
    height: implicitHeight
    radius: Theme.u(Theme.radiusTile)
    color: Theme.card
    opacity: enabled ? 1 : 0.4
    Accessible.role: Accessible.Button
    Accessible.name: text

    Column {
        anchors.centerIn: parent
        spacing: Theme.u(6)
        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            path: tile.path
            size: 22
            }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: tile.text
            size: 14
            weight: 600
        }
    }
    Pressable {
        anchors.fill: parent
        radius: tile.radius
        enabled: tile.enabled
        onClicked: tile.clicked()
    }
}
