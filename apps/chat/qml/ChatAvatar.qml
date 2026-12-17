import QtQuick
import Wild.Ui
import WildChat.Backend

// A chat's picture once it has downloaded, its initial on a gradient until
// then (or when it has none). Saved messages get a bookmark instead.
Item {
    id: avatar
    property string name
    property url photo
    property string kind
    property real size: 52
    width: Theme.u(size)
    height: width

    Avatar {
        visible: picture.status !== Image.Ready && avatar.kind !== "saved"
        anchors.fill: parent
        name: avatar.name
        size: avatar.size
        // The demo uses the boards' colours for the boards' people.
        tone: App.demo ? ["Sam", "Ana Reyes", "Jo", "Team catch-up"].indexOf(avatar.name) : -1
    }
    AccentFill {
        visible: avatar.kind === "saved"
        anchors.fill: parent
        Icon {
            anchors.centerIn: parent
            size: avatar.size * 0.42
            color: Theme.accentInk
            path: "M19 21l-7-5-7 5V5a2 2 0 0 1 2-2h10a2 2 0 0 1 2 2z"
        }
    }
    RoundedImage {
        id: picture
        anchors.fill: parent
        radius: width / 2
        source: avatar.kind === "saved" ? "" : avatar.photo
        sourceSize.width: width
        sourceSize.height: height
        visible: status === Image.Ready
    }
}
