import QtQuick
import Wild.Ui

// A call control from the InCall board: 72 high, radius 16, #1d1f21 with no
// border, 22 point icon over a 12 point label. On: the accent
// gradient with dark content. Unavailable controls are dimmed and say why
// when tapped.
Item {
    id: tile
    property string text
    property string path
    property bool checked: false
    property bool available: true
    signal clicked()
    signal unavailableClicked()

    height: Theme.u(72)
    opacity: available ? 1 : 0.4
    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.checked: checked

    Rectangle {
        anchors.fill: parent
        radius: Theme.u(16)
        color: Theme.surface2
    }
    AccentFill {
        anchors.fill: parent
        radius: Theme.u(16)
        opacity: tile.checked ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.ms(220) } }
    }
    Column {
        anchors.centerIn: parent
        spacing: Theme.u(6)
        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            path: tile.path
            size: 22
            color: tile.checked ? Theme.accentInk : Theme.textPrimary
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: tile.text
            size: 12
            weight: 600
            color: tile.checked ? Theme.accentInk : Theme.textPrimary
        }
    }
    Pressable {
        anchors.fill: parent
        radius: Theme.u(16)
        onClicked: tile.available ? tile.clicked() : tile.unavailableClicked()
    }
}
