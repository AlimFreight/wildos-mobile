import QtQuick
import Wild.Ui
import WildPhotos.Backend

// Library: every photo, newest day first, and the privacy note.
Item {
    id: view
    property var home
    readonly property alias photos: grid.photos

    readonly property string privacyText: Sharer.stripMetadata
        ? qsTr("Stored only on this phone. Location is removed when you share.")
        : qsTr("Stored only on this phone. Location is kept when you share.")

    LargeHeader {
        id: header
        width: parent.width
        title: qsTr("Library")
        actionText: view.home.selecting ? qsTr("Cancel") : qsTr("Select")
        onActionClicked: view.home.selecting ? view.home.endSelection() : (view.home.selecting = true)
    }

    PhotoGridView {
        id: grid
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        home: view.home
        visible: count > 0
        footer: Item {
            width: grid.width
            height: note.height + Theme.u(16 + 24)
            NoteCard {
                id: note
                x: Theme.u(16)
                y: Theme.u(16)
                width: parent.width - 2 * x
                text: view.privacyText
            }
        }
    }

    // Nothing on the phone yet.
    Column {
        visible: grid.count === 0 && !Library.loading
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(120)
        spacing: Theme.u(8)
        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            path: "M5 4h14a2 2 0 0 1 2 2v12a2 2 0 0 1 -2 2h-14a2 2 0 0 1 -2 -2v-12a2 2 0 0 1 2 -2zM3 16l5-5 4 4 3-3 6 6M15.5 7.5a1.5 1.5 0 1 1 0 3a1.5 1.5 0 1 1 0 -3z"
            size: 40
            color: Theme.textSecondary
        }
        Item { width: 1; height: Theme.u(8) }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("No photos yet")
            size: 20
            weight: 600
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width - Theme.u(80)
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("Photos you take or save on this phone show up here.")
            size: 15
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
        }
        Item { width: 1; height: Theme.u(24) }
        NoteCard {
            x: Theme.u(16)
            width: parent.width - 2 * x
            text: view.privacyText
        }
    }
}
