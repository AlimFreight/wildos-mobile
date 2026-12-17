import QtQuick
import Wild.Ui
import WildReel
import "Fmt.js" as Fmt

// A playlist made on this phone. Long-press a video to take it out.
PlainPage {
    id: page
    property var app
    property string localId
    readonly property var playlist: app.playlists.find(p => p.id === localId) || { title: "", items: [] }

    title: playlist.title
    bottomReserve: app.playerReserve
    model: playlist.items

    header: Column {
        width: page.list.width
        spacing: Theme.u(4)
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            text: page.playlist.title
            size: 22
            weight: 600
            wrapMode: Text.WordWrap
        }
        Label {
            x: Theme.u(22)
            text: Fmt.n(page.playlist.items.length, qsTr("%1 video, on this phone"), qsTr("%1 videos, on this phone"))
            size: 14
            color: Theme.textSecondary
        }
        Item { width: 1; height: Theme.u(12) }
        Row {
            x: Theme.u(16)
            width: parent.width - 2 * x
            spacing: Theme.u(8)
            Button {
                width: (parent.width - parent.spacing) / 2
                size: "medium"
                text: qsTr("Play all")
                enabled: page.playlist.items.length > 0
                onClicked: page.app.watchVideo(page.playlist.items[0], page.playlist.items)
            }
            Button {
                width: (parent.width - parent.spacing) / 2
                size: "medium"
                style: "secondary"
                text: qsTr("Delete")
                onClicked: confirm.open = true
            }
        }
        Item { width: 1; height: Theme.u(12) }
    }

    delegate: MediaRow {
        required property var modelData
        width: page.list.width
        inset: Theme.u(16)
        wide: true
        thumb: modelData.thumb || ""
        title: modelData.title
        subtitle: modelData.channelName || ""
        badge: Fmt.duration(modelData.duration)
        onClicked: page.app.watchVideo(modelData, page.playlist.items)
        onPressAndHold: {
            page.app.removeFromPlaylist(page.localId, modelData.id)
            page.app.toast(qsTr("Removed from %1").arg(page.playlist.title))
        }
    }

    StateView {
        anchors.centerIn: parent
        width: parent.width - Theme.u(64)
        visible: page.playlist.items.length === 0
        icon: "folder"
        title: qsTr("No videos yet")
        body: qsTr("Tap Save under a video to add it here.")
    }

    overlay: ConfirmSheet {
        id: confirm
        anchors.fill: parent
        title: qsTr("Delete %1?").arg(page.playlist.title)
        body: qsTr("The videos stay on YouTube; only this list goes.")
        confirmText: qsTr("Delete playlist")
        destructive: true
        onConfirmed: {
            confirm.open = false
            page.app.deletePlaylist(page.localId)
            page.back()
        }
        onCancelled: confirm.open = false
    }
}
