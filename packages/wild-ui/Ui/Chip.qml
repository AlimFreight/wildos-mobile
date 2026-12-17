import QtQuick

// A 44 point pill with an icon and a short label ("Protected and up to
// date"). icon "protected" draws the filled shield; any other value is an
// Icons name drawn in iconColor.
Rectangle {
    id: chip
    property string text
    property string icon: "protected"
    property color iconColor: Theme.shield
    property bool interactive: false
    signal clicked()

    implicitHeight: Theme.u(44)
    implicitWidth: row.implicitWidth + Theme.u(10) + Theme.u(16)
    height: implicitHeight
    width: implicitWidth
    radius: Theme.u(Theme.radiusControl)
    color: Theme.controlFill
    Accessible.role: interactive ? Accessible.Button : Accessible.StaticText
    Accessible.name: text

    Row {
        id: row
        x: Theme.u(chip.icon.length > 0 ? 10 : 16)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(8)
        ShieldMark {
            visible: chip.icon === "protected"
            anchors.verticalCenter: parent.verticalCenter
            size: 22
        }
        Icon {
            visible: chip.icon.length > 0 && chip.icon !== "protected"
            anchors.verticalCenter: parent.verticalCenter
            name: chip.icon !== "protected" ? chip.icon : ""
            size: 20
            color: chip.iconColor
        }
        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: chip.text
            size: 15
            weight: 600
        }
    }

    Pressable {
        scaleTarget: chip
        anchors.fill: parent
        radius: parent.radius
        enabled: chip.interactive
        visible: chip.interactive
        onClicked: chip.clicked()
    }
}
