import QtQuick

// A 52 point on/off tile with an icon, a name and its state (lock screen
// shortcuts). The accent with on-accent ink when on, surface 2 with a
// line edge when off.
Rectangle {
    id: tile
    property string text
    property string icon
    property bool checked: false
    property string checkedText: qsTr("On")
    property string uncheckedText: qsTr("Off")
    signal toggled(bool checked)

    readonly property color fg: checked ? Theme.accentInk : Theme.textPrimary

    implicitHeight: Theme.u(52)
    height: implicitHeight
    radius: Theme.u(Theme.radiusControl)
    color: checked ? Theme.accent : Theme.tile
    border.width: checked ? 0 : 1
    border.color: Theme.border
    Accessible.role: Accessible.CheckBox
    Accessible.name: text
    Accessible.checked: checked
    Behavior on color { ColorAnimation { duration: Theme.switchMs } }

    Icon {
        id: glyph
        x: Theme.u(14)
        anchors.verticalCenter: parent.verticalCenter
        name: tile.icon
        size: 22
        color: tile.fg
    }
    Label {
        anchors.left: glyph.right
        anchors.leftMargin: Theme.u(10)
        anchors.right: stateText.left
        anchors.verticalCenter: parent.verticalCenter
        text: tile.text
        size: 15
        weight: 600
        color: tile.fg
        elide: Text.ElideRight
    }
    Label {
        id: stateText
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(14)
        anchors.verticalCenter: parent.verticalCenter
        text: tile.checked ? tile.checkedText : tile.uncheckedText
        size: 13
        weight: 600
        color: tile.fg
        opacity: 0.8
    }
    Pressable {
        anchors.fill: parent
        radius: tile.radius
        scaleTarget: tile
        onClicked: tile.toggled(!tile.checked)
    }
}
