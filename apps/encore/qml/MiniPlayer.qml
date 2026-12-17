import QtQuick
import Wild.Ui
import WildEncore
import "MediaIcons.js" as MI

// The playing song above the tabs, in the pull-down's media card style:
// cover, title, artist, a thin progress line, and play or pause in a white
// circle. Tap to open the full player; swipe up does the same.
Rectangle {
    id: mini
    property var app
    signal openRequested()

    height: Theme.u(64)
    radius: Theme.u(Theme.radiusCard)
    color: Theme.surface1
    border.color: Theme.border
    border.width: 1
    Accessible.role: Accessible.Button
    Accessible.name: app.current ? qsTr("Now playing: %1").arg(app.current.title) : ""

    MouseArea {
        anchors.fill: parent
        property real startY: 0
        onPressed: (m) => startY = m.y
        onReleased: (m) => { if (startY - m.y > Theme.u(30)) mini.openRequested() }
        onClicked: mini.openRequested()
    }

    Cover {
        id: art
        x: Theme.u(10)
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.u(44)
        height: width
        corner: Theme.u(10)
        source: mini.app.current ? mini.app.current.thumb : ""
    }
    Column {
        anchors.left: art.right
        anchors.leftMargin: Theme.u(12)
        anchors.right: nextButton.left
        anchors.rightMargin: Theme.u(4)
        anchors.verticalCenter: parent.verticalCenter
        Label {
            width: parent.width
            text: mini.app.current ? mini.app.current.title : ""
            size: 15
            weight: 600
            elide: Text.ElideRight
        }
        Label {
            width: parent.width
            text: mini.app.loadError.length > 0 ? mini.app.loadError : (mini.app.current ? mini.app.current.artistName : "")
            size: 13
            color: mini.app.loadError.length > 0 ? Theme.textDestructive : Theme.textSecondary
            elide: Text.ElideRight
        }
    }
    Rectangle {
        id: playButton
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(10)
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.u(44)
        height: width
        radius: width / 2
        color: "white"
        Accessible.role: Accessible.Button
        Accessible.name: mini.app.playing ? qsTr("Pause") : qsTr("Play")
        Spinner {
            anchors.centerIn: parent
            size: 22
            running: mini.app.loading
        }
        Icon {
            anchors.centerIn: parent
            visible: !mini.app.loading
            path: mini.app.playing ? MI.pause : MI.play
            filled: true
            size: 20
            color: Theme.textOnLight
        }
        Pressable { anchors.fill: parent; radius: width / 2; onClicked: mini.app.toggle() }
    }
    IconButton {
        id: nextButton
        anchors.right: playButton.left
        anchors.verticalCenter: parent.verticalCenter
        path: MI.next
        filled: true
        iconSize: 22
        label: qsTr("Next song")
        onClicked: mini.app.next(false)
    }

    // Progress along the bottom edge, inside the rounded card.
    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: Theme.u(18)
        anchors.rightMargin: Theme.u(18)
        height: Theme.u(2)
        Rectangle { anchors.fill: parent; radius: height / 2; color: Theme.border }
        Rectangle {
            height: parent.height
            radius: height / 2
            width: mini.app.duration > 0 ? parent.width * Math.min(1, mini.app.position / mini.app.duration) : 0
            color: "white"
        }
    }
}
