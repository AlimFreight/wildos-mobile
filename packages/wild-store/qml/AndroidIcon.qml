import QtQuick
import Wild.Ui
import WildStore

// The icon of an Android row. An app's own icon, from its launcher once it
// is installed or from F-Droid's index once that has been read, sits on a
// tile of the set like any icon without Wild OS art. Before that, and for
// Android apps itself, a tile with Android's head drawn in the set's line
// style.
Item {
    id: root
    property string source
    property real size: 54

    implicitWidth: Theme.u(size)
    implicitHeight: Theme.u(size)

    // Android's own icon as it is: a full tile already, drawn by Android.
    // Wild.Ui's AppIcon put nothing on screen for these PNGs in the Store.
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

    Rectangle {
        anchors.fill: parent
        visible: image.status !== Image.Ready
        radius: width * 15 / 64
        color: Theme.surface4
        Icon {
            anchors.centerIn: parent
            size: root.size * 0.56
            color: Theme.accent
            path: "M4 17a8 8 0 0 1 16 0zM8 6.5l1.4 2.4M16 6.5l-1.4 2.4M9 13.2h0.01M15 13.2h0.01"
        }
    }
}
