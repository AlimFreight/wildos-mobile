import QtQuick

// A colour choice: a dot inside a ring that turns white when chosen.
// Wallpaper colours use 52 / 40, clock colours 46 / 34.
Item {
    id: swatch
    property color color
    property bool selected: false
    property real ringSize: 52
    property real dotSize: 40
    property string label
    signal clicked()

    implicitWidth: Theme.u(ringSize)
    implicitHeight: Theme.u(ringSize)
    Accessible.role: Accessible.RadioButton
    Accessible.name: label
    Accessible.checked: selected

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "transparent"
        border.width: Theme.u(2)
        border.color: swatch.selected ? Theme.textPrimary : "transparent"
    }
    Rectangle {
        anchors.centerIn: parent
        width: Theme.u(swatch.dotSize)
        height: width
        radius: width / 2
        color: swatch.color
    }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: swatch.clicked()
    }
}
