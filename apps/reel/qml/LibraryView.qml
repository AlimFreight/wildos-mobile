import QtQuick
import Wild.Ui
import WildReel
import "Fmt.js" as Fmt
import "MediaIcons.js" as MI

// Everything kept on the phone: subscriptions, playlists, downloads,
// history, and the app's settings. Built from Settings' grouped lists.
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
            title: qsTr("Subscriptions")
            iconSource: ""
            icon: "person"
            value: library.app.subscriptions.length > 0 ? String(library.app.subscriptions.length) : ""
            onClicked: library.app.push(Qt.resolvedUrl("SubscriptionsPage.qml"), { app: library.app })
        }
        ListRow {
            title: qsTr("Downloads")
            icon: "download"
            value: library.app.downloads.length > 0 ? String(library.app.downloads.length) : ""
            onClicked: library.app.push(Qt.resolvedUrl("DownloadsPage.qml"), { app: library.app })
        }
        ListRow {
            title: qsTr("History")
            icon: "timer"
            onClicked: library.app.push(Qt.resolvedUrl("HistoryPage.qml"), { app: library.app })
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
            Pressable {
                anchors.fill: parent
                anchors.margins: -Theme.u(12)
                onClicked: library.app.askSave(null)
            }
        }
    }
    Gap { size: 8 }
    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        visible: library.app.playlists.length === 0
        text: qsTr("Long-press a video, or tap Save under it, to start a playlist.")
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
                subtitle: Fmt.n(modelData.items.length, qsTr("%1 video"), qsTr("%1 videos"))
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
            iconSource: ""
            icon: "info"
            onClicked: library.app.push(Qt.resolvedUrl("SettingsPage.qml"), { app: library.app })
        }
    }

    Gap { size: 22 }
    NoteCard {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        text: qsTr("No account and no ads. What you watch and follow is kept only on this phone.")
    }
}
