import QtQuick
import Wild.Ui
import WildEncore
import "Fmt.js" as Fmt
import "MediaIcons.js" as MI

// Your music on this phone: liked songs, songs kept offline, playlists,
// albums and artists. Nothing of it is on a Google account.
Page {
    id: library
    property var app
    headerStyle: "none"
    background: Theme.bgApp
    bottomPadding: 24 + app.playerReserve / Theme.u(1)

    LargeHeader { width: parent.width; title: qsTr("Library") }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        ListRow {
            title: qsTr("Liked songs")
            icon: "check"
            value: library.app.liked.length > 0 ? String(library.app.liked.length) : ""
            onClicked: library.app.push(Qt.resolvedUrl("TrackListPage.qml"), { app: library.app, source: "liked" })
        }
        ListRow {
            title: qsTr("On this phone")
            subtitle: qsTr("Plays with no connection")
            icon: "download"
            value: library.app.offline.length > 0 ? String(library.app.offline.length) : ""
            onClicked: library.app.push(Qt.resolvedUrl("TrackListPage.qml"), { app: library.app, source: "offline" })
        }
        ListRow {
            title: qsTr("Albums")
            icon: "folder"
            value: library.app.albums.length > 0 ? String(library.app.albums.length) : ""
            onClicked: library.app.push(Qt.resolvedUrl("CollectionPage.qml"), { app: library.app, source: "albums" })
        }
        ListRow {
            title: qsTr("Artists")
            icon: "person"
            value: library.app.artists.length > 0 ? String(library.app.artists.length) : ""
            onClicked: library.app.push(Qt.resolvedUrl("CollectionPage.qml"), { app: library.app, source: "artists" })
        }
    }

    Gap { size: 22 }
    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.u(32)
        SectionHeader { x: Theme.u(22); anchors.verticalCenter: parent.verticalCenter; text: qsTr("Playlists") }
        Label {
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(22)
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("New")
            size: 15
            weight: 600
            color: Theme.accent
            Pressable { anchors.fill: parent; anchors.margins: -Theme.u(12); onClicked: library.app.askSave(null) }
        }
    }
    Gap { size: 8 }
    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        visible: library.app.playlists.length === 0
        text: qsTr("Tap the dots beside a song to add it to a playlist.")
        size: 14
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        visible: library.app.playlists.length > 0
        Repeater {
            model: library.app.playlists
            delegate: ListRow {
                required property var modelData
                title: modelData.title
                subtitle: Fmt.n(modelData.items.length, qsTr("%1 song"), qsTr("%1 songs"))
                iconSource: modelData.items.length > 0 ? modelData.items[0].thumb : ""
                icon: "folder"
                onClicked: library.app.openLocalPlaylist(modelData.id)
            }
        }
    }

    Gap { size: 22 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        ListRow {
            title: qsTr("Settings")
            icon: "info"
            onClicked: library.app.push(Qt.resolvedUrl("SettingsPage.qml"), { app: library.app })
        }
    }
    Gap { size: 22 }
    NoteCard {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        text: qsTr("No account and no ads. Your library is kept only on this phone.")
    }
}
