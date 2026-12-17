import QtQuick
import Wild.Ui

// The 44 point round buttons over the viewfinder: 45% black, a 20 point
// line icon (or a short text such as the video size), and a small gold
// badge when set (flash auto, timer seconds).
Item {
    id: button
    property string path
    property color tint: "#ffffff"
    property string badge
    property string text
    signal clicked()

    width: Theme.u(44)
    height: Theme.u(44)
    opacity: enabled ? 1 : 0.4
    Accessible.role: Accessible.Button

    Rectangle {
        anchors.fill: parent
        radius: Theme.cornerFor(width)
        color: Qt.rgba(0, 0, 0, 0.45)
    }
    Label {
        anchors.centerIn: parent
        visible: button.text.length > 0
        text: button.text
        size: 12
        weight: 700
        color: button.tint
    }
    Icon {
        anchors.centerIn: parent
        visible: button.text.length === 0
        path: button.path
        size: 20
        color: button.tint
    }
    Rectangle {
        visible: button.badge.length > 0
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: -Theme.u(2)
        height: Theme.u(16)
        width: Math.max(height, badgeText.implicitWidth + Theme.u(8))
        radius: height / 2
        color: "#ffd27a"
        Label {
            id: badgeText
            anchors.centerIn: parent
            text: button.badge
            size: 11
            weight: 700
            color: Theme.textOnLight
        }
    }
    MouseArea {
        anchors.fill: parent
        onClicked: button.clicked()
    }
}
