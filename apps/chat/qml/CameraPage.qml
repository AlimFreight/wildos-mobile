import QtQuick
import QtMultimedia
import Wild.Ui
import WildChat.Backend

// Take a photo for the chat. The camera comes through the broker, which asks
// the person the first time; the picture is checked before it goes.
Item {
    id: page
    property var app
    property Item pageStack
    property var target          // the conversation's MessageModel
    property string shot: ""

    Rectangle { anchors.fill: parent; color: "black" }

    Camera {
        id: camera
        videoSink: viewfinder.videoSink
        onCaptured: (path) => page.shot = path
    }
    Component.onCompleted: camera.start(qsTr("It asked because you tapped Camera in a chat."))
    Component.onDestruction: camera.stop()

    VideoOutput {
        id: viewfinder
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectCrop
        visible: page.shot.length === 0
    }
    Image {
        anchors.fill: parent
        fillMode: Image.PreserveAspectFit
        source: page.shot.length > 0 ? "file://" + page.shot : ""
        visible: page.shot.length > 0
    }

    Column {
        visible: !camera.active && !camera.starting && page.shot.length === 0
        anchors.centerIn: parent
        width: parent.width - Theme.u(64)
        spacing: Theme.u(8)
        Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "camera"; size: 40; color: Theme.textSecondary }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: camera.error === "denied" ? qsTr("Camera is off for %1").arg(App.name)
                : camera.error === "switched-off" ? qsTr("Camera is switched off")
                : camera.error === "absent" ? qsTr("No camera found")
                : qsTr("The camera did not start")
            size: 20
            weight: 600
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: camera.error === "denied" ? qsTr("Allow it in Settings, Privacy and security, then try again.")
                : camera.error === "switched-off" ? qsTr("Turn Camera on in quick controls, then try again.")
                : camera.error === "absent" ? qsTr("This phone has no camera an app can use right now.")
                : qsTr("Another app may be using it.")
            size: 15
            color: Theme.textSecondary
        }
    }

    RoundButton {
        x: Theme.u(16)
        y: Theme.topInset + Theme.u(12)
        icon: "close"
        Accessible.name: qsTr("Close camera")
        onClicked: page.pageStack.pop()
    }

    // Shutter, or after the shot: retake and send.
    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.bottomInset + Theme.u(36)
        height: Theme.u(76)

        Rectangle {
            visible: page.shot.length === 0 && camera.active
            anchors.centerIn: parent
            width: Theme.u(76)
            height: width
            radius: width / 2
            color: "transparent"
            border.color: "white"
            border.width: Theme.u(4)
            Rectangle {
                anchors.centerIn: parent
                width: Theme.u(62)
                height: width
                radius: width / 2
                color: "white"
            }
            MouseArea { anchors.fill: parent; onClicked: camera.capture() }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Take photo")
        }
        Button {
            visible: page.shot.length > 0
            x: Theme.u(16)
            anchors.verticalCenter: parent.verticalCenter
            width: (parent.width - Theme.u(42)) / 2
            text: qsTr("Retake")
            style: "secondary"
            size: "medium"
            onClicked: page.shot = ""
        }
        Button {
            visible: page.shot.length > 0
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(16)
            anchors.verticalCenter: parent.verticalCenter
            width: (parent.width - Theme.u(42)) / 2
            text: qsTr("Send")
            style: "primary"
            size: "medium"
            onClicked: {
                page.target.sendMedia(page.shot, "", 0)
                page.pageStack.pop()
            }
        }
    }
}
