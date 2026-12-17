import QtQuick
import Wild.Ui

// Turn by turn: the next manoeuvre, how far off it is, and the road it
// leads onto, large enough to read at a glance in a car mount.
Rectangle {
    id: banner
    readonly property var g: Maps.guidance

    height: Theme.u(108)
    radius: Theme.u(Theme.radiusCard)
    color: Theme.surface2
    border.color: Theme.border
    border.width: 1
    Accessible.role: Accessible.StaticText
    Accessible.name: (g.toTurn || "") + ", " + (g.turnText || "") + " " + (g.street || "")

    Rectangle {
        id: arrowBox
        x: Theme.u(14)
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.u(72)
        height: width
        radius: Theme.u(18)
        color: Theme.surface3
        TurnIcon {
            anchors.centerIn: parent
            turn: banner.g.turn || "straight"
            size: 44
        }
        Label {
            visible: (banner.g.exit || 0) > 0
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Theme.u(6)
            text: banner.g.exit || ""
            size: 13
            weight: 700
        }
    }
    Column {
        anchors.left: arrowBox.right
        anchors.leftMargin: Theme.u(14)
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(14)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(2)
        Label {
            width: parent.width
            text: banner.g.finished ? qsTr("Arrived") : (banner.g.toTurn || "")
            size: 34
            weight: 700
            tracking: -0.015
        }
        Label {
            width: parent.width
            text: (banner.g.street || "").length > 0 ? banner.g.street : (banner.g.turnText || "")
            size: 17
            weight: 500
            color: Theme.textBody
            elide: Text.ElideRight
        }
    }
}
