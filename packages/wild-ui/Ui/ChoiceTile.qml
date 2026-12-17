import QtQuick

// A choice in a grid of tiles (icon Look and Shape, clock face): #1b1c20,
// radius 16; when chosen surface 3 with a 2 point accent ring. Put the
// preview inside; label is optional.
Rectangle {
    id: tile
    property bool selected: false
    property string label
    property real tileHeight: 72
    property real labelSize: 13
    default property alias content: holder.data
    signal clicked()

    implicitHeight: Theme.u(tileHeight)
    height: implicitHeight
    radius: Theme.u(Theme.radiusChoice)
    color: selected ? Theme.tileOn : Theme.tile
    border.width: Theme.u(2)
    border.color: selected ? Theme.selection : "transparent"
    Accessible.role: Accessible.RadioButton
    Accessible.name: label
    Accessible.checked: selected

    Column {
        anchors.centerIn: parent
        spacing: Theme.u(5)
        Item {
            id: holder
            anchors.horizontalCenter: parent.horizontalCenter
            width: childrenRect.width
            height: childrenRect.height
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: tile.label.length > 0
            text: tile.label
            size: tile.labelSize
            weight: 600
        }
    }

    Pressable {
        anchors.fill: parent
        radius: tile.radius
        scaleTarget: tile
        onClicked: tile.clicked()
    }
}
