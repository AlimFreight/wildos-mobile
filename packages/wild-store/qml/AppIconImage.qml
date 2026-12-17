import QtQuick
import Wild.Ui
import WildStore

// An app's icon. Its own icon from the repository when it has one; when it
// has none, Wild OS's shared art for that kind of app if there is some
// (Wild.Ui AppIcon, the Icons board's Colour look, as the Store boards
// draw); otherwise an empty rounded tile with the first letter of its
// name, never another app's artwork.
Item {
    id: root
    property string source
    property string name
    property string appId
    property real size: 54

    implicitWidth: Theme.u(size)
    implicitHeight: Theme.u(size)

    Image {
        id: image
        anchors.fill: parent
        source: root.source
        sourceSize.width: width * 2
        sourceSize.height: height * 2
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
        asynchronous: true
        visible: status === Image.Ready
    }

    AppIcon {
        id: art
        anchors.fill: parent
        size: parent.width
        look: "colour"
        // org.example.Calculator is a calculator, as far as art goes.
        key: root.appId.length > 0 ? root.appId.split(".").pop().toLowerCase() : ""
        visible: image.status !== Image.Ready && known
    }

    Rectangle {
        anchors.fill: parent
        visible: image.status !== Image.Ready && !art.known
        radius: width * 15 / 64
        color: Theme.surface4
        Label {
            anchors.centerIn: parent
            text: root.name.length > 0 ? root.name.charAt(0).toUpperCase() : ""
            size: root.size * 0.42
            weight: 600
            color: Theme.textSecondary
        }
    }
}
