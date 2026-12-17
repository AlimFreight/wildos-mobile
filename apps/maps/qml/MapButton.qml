import QtQuick
import Wild.Ui

// A round button floating over the map: the boards' #17181b surface with
// the #2f3033 rim, 48 points, so it reads over any map colour.
Rectangle {
    id: button
    property string path
    property string label
    property bool active: false
    property real iconSize: 22
    signal clicked()

    width: Theme.u(48)
    height: width
    radius: width / 2
    color: Theme.surface1
    border.color: Theme.border
    border.width: 1
    Accessible.role: Accessible.Button
    Accessible.name: label

    Icon {
        anchors.centerIn: parent
        path: button.path
        size: button.iconSize
        color: button.active ? Theme.accent : Theme.textPrimary
        filled: button.active
    }
    Pressable {
        anchors.fill: parent
        radius: width / 2
        onClicked: button.clicked()
    }
}
