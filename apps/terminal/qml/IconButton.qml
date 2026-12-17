import QtQuick
import Wild.Ui

// The Session board's square buttons: 40 points with 10 corners, filled or
// bare, holding one line icon.
Rectangle {
    id: button
    property string icon
    property string path
    property real iconSize: 20
    property bool filled: true
    signal clicked()

    width: Theme.u(40)
    height: Theme.u(40)
    radius: Theme.u(10)
    color: filled ? TermColours.barTile : "transparent"
    Accessible.role: Accessible.Button

    Icon {
        anchors.centerIn: parent
        path: button.path.length > 0 ? button.path : (Icons[button.icon] !== undefined ? Icons[button.icon] : "")
        size: button.iconSize
        strokeWidth: 1.8
        color: TermColours.barInk
    }
    Pressable {
        anchors.fill: parent
        radius: parent.radius
        scaleTarget: button
        onClicked: button.clicked()
    }
}
