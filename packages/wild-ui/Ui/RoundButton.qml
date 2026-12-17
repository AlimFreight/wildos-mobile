import QtQuick

// The 44 point single-icon button. Back is a bare chevron with the 44 point
// tap area and nothing behind it; any other icon sits on a filled rounded
// square whose corner follows its size (Theme.shapeRadius).
Rectangle {
    id: button
    property string icon: "back"
    property real iconSize: 22
    property real iconStroke: bare ? 1.8 : 2
    property real size: 44
    readonly property bool bare: icon === "back"
    signal clicked()

    implicitWidth: Theme.u(size)
    implicitHeight: Theme.u(size)
    radius: Theme.u(Theme.shapeRadius(size))
    color: bare ? "transparent" : Theme.surface2
    Accessible.role: Accessible.Button
    Accessible.name: icon === "back" ? qsTr("Back") : icon

    Icon {
        anchors.centerIn: parent
        name: button.icon
        size: button.iconSize
        strokeWidth: button.iconStroke
    }

    Pressable {
        scaleTarget: button
        anchors.fill: parent
        radius: parent.radius
        onClicked: button.clicked()
    }
}
