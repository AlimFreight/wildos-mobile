import QtQuick
import Wild.Ui

// A recording, as drawn behind the Prompt board: a 40 point play disc, the
// name at 16 points, when at 13 and the length at 14, 64 high with a
// #252729 rule above.
Item {
    id: row
    property var recording: ({})
    property bool playing: false
    signal play()
    signal remove()

    implicitHeight: Theme.u(64)
    Accessible.role: Accessible.ListItem
    Accessible.name: (recording.name || "") + ", " + (recording.when || "") + ", " + (recording.length || "")

    Rectangle {
        width: parent.width
        height: 1
        color: Theme.divider
    }

    Rectangle {
        id: disc
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.u(40)
        height: width
        radius: width / 2
        color: Theme.surface2
        Icon {
            anchors.centerIn: parent
            size: 14
            filled: true
            path: row.playing ? "M6 5h4v14H6zM14 5h4v14h-4z" : "M7 4l13 8-13 8z"
        }
        Pressable {
            anchors.fill: parent
            radius: width / 2
            Accessible.name: row.playing ? qsTr("Stop") : qsTr("Play")
            onClicked: row.play()
        }
    }

    Column {
        anchors.left: disc.right
        anchors.leftMargin: Theme.u(12)
        anchors.right: length.left
        anchors.rightMargin: Theme.u(12)
        anchors.verticalCenter: parent.verticalCenter
        Label {
            width: parent.width
            text: row.recording.name || ""
            size: 16
            weight: 500
            elide: Text.ElideRight
        }
        Label {
            text: row.recording.when || ""
            size: 13
            color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.7)
        }
    }

    Label {
        id: length
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        text: row.recording.length || ""
        size: 14
        color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.7)
        font.features: { "tnum": 1 }
    }

    // Press and hold to delete, like elsewhere on the phone.
    MouseArea {
        anchors.fill: parent
        anchors.leftMargin: disc.width + Theme.u(12)
        pressAndHoldInterval: 600
        onPressAndHold: row.remove()
    }
}
