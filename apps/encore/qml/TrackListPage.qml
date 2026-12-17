import QtQuick
import Wild.Ui
import WildEncore
import "Fmt.js" as Fmt

// A list of songs kept on the phone: liked songs, songs saved for offline,
// or a playlist made here. Play, shuffle, and for the first two, keep them
// all offline.
PlainPage {
    id: page
    property var app
    property string source: "liked"
    property string localId
    readonly property var playlist: source === "playlist" ? (app.playlists.find(p => p.id === localId) || { title: "", items: [] }) : null
    readonly property var tracks: source === "liked" ? app.liked : source === "offline" ? app.offline : playlist.items

    title: source === "liked" ? qsTr("Liked songs") : source === "offline" ? qsTr("On this phone") : playlist.title
    bottomReserve: app.playerReserve
    model: tracks

    header: Column {
        width: page.list.width
        spacing: Theme.u(4)
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            text: page.title
            size: 22
            weight: 600
            wrapMode: Text.WordWrap
        }
        Label {
            x: Theme.u(22)
            text: page.source === "offline"
                ? Fmt.join([Fmt.n(page.tracks.length, qsTr("%1 song"), qsTr("%1 songs")), Fmt.bytes(page.tracks.reduce((s, t) => s + (t.size || 0), 0))])
                : Fmt.n(page.tracks.length, qsTr("%1 song"), qsTr("%1 songs"))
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
                text: qsTr("Play")
                enabled: page.tracks.length > 0
                onClicked: page.app.playTracks(page.tracks, 0)
            }
            Button {
                width: (parent.width - parent.spacing) / 2
                size: "medium"
                style: "secondary"
                text: qsTr("Shuffle")
                enabled: page.tracks.length > 0
                onClicked: { page.app.playTracks(page.tracks, Math.floor(Math.random() * page.tracks.length)); page.app.shuffle() }
            }
        }
        Item { width: 1; height: Theme.u(8) }
        ListGroup {
            x: Theme.u(16)
            width: parent.width - 2 * x
            visible: page.source !== "offline" && page.tracks.length > 0
            ListRow {
                title: qsTr("Keep all on this phone")
                icon: "download"
                chevron: false
                onClicked: page.app.keepOffline(page.tracks)
            }
            ListRow {
                visible: page.source === "playlist"
                title: qsTr("Delete playlist")
                icon: "trash"
                titleColor: Theme.textDestructive
                chevron: false
                onClicked: confirm.open = true
            }
        }
        Item { width: 1; height: Theme.u(8) }
    }

    delegate: TrackRow {
        required property var modelData
        width: page.list.width
        inset: Theme.u(16)
        item: modelData
        app: page.app
        onClicked: page.app.playTracks(page.tracks, page.tracks.findIndex(t => t.id === modelData.id))
    }

    StateView {
        anchors.centerIn: parent
        width: parent.width - Theme.u(64)
        visible: page.tracks.length === 0
        icon: page.source === "offline" ? "download" : "check"
        title: page.source === "liked" ? qsTr("No liked songs yet") : page.source === "offline" ? qsTr("Nothing saved yet") : qsTr("No songs yet")
        body: page.source === "offline" ? qsTr("Save songs, albums or playlists here to play them with no connection.")
                                        : qsTr("Tap the dots beside a song to add it.")
    }

    overlay: ConfirmSheet {
        id: confirm
        title: qsTr("Delete %1?").arg(page.title)
        body: qsTr("The songs stay on YouTube Music; only this list goes.")
        confirmText: qsTr("Delete playlist")
        onConfirmed: { confirm.open = false; page.app.deletePlaylist(page.localId); page.back() }
        onCancelled: confirm.open = false
    }
}
