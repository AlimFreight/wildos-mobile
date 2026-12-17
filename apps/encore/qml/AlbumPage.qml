import QtQuick
import Wild.Ui
import WildEncore
import "Fmt.js" as Fmt

// An album: the cover, who made it, Play and Shuffle, Save, Offline and
// Share, then the songs by number.
PlainPage {
    id: page
    property var app
    property string albumId
    property var album: null
    property var tracks: []
    property string error
    property bool loading: true

    bottomReserve: app.playerReserve
    model: tracks

    function load() {
        loading = true
        error = ""
        Engine.call({ op: "music_album", id: albumId }, (r, err, kind) => {
            loading = false
            if (!r) { error = Fmt.problem(kind); return }
            album = r.album
            title = r.album.title
            tracks = r.items
        })
    }
    Component.onCompleted: load()

    header: Column {
        width: page.list.width
        visible: page.album !== null
        spacing: Theme.u(4)
        Cover {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Theme.u(220)
            height: width
            corner: Theme.u(Theme.radiusCard)
            source: page.album ? page.album.thumb : ""
        }
        Item { width: 1; height: Theme.u(12) }
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            horizontalAlignment: Text.AlignHCenter
            text: page.album ? page.album.title : ""
            size: 22
            weight: 600
            wrapMode: Text.WordWrap
        }
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            horizontalAlignment: Text.AlignHCenter
            text: page.album ? page.album.artistName : ""
            size: 16
            weight: 500
            color: Theme.accent
            Pressable {
                anchors.fill: parent
                enabled: page.album && !!page.album.artistId
                onClicked: page.app.openArtist(page.album.artistId)
            }
        }
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            horizontalAlignment: Text.AlignHCenter
            text: page.album ? Fmt.join([page.album.type === "Single" ? qsTr("Single") : page.album.type === "Ep" ? qsTr("EP") : qsTr("Album"),
                                         page.album.year, Fmt.n(page.tracks.length, qsTr("%1 song"), qsTr("%1 songs"))]) : ""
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
        Item { width: 1; height: Theme.u(4) }
        Row {
            x: Theme.u(16)
            width: parent.width - 2 * x
            spacing: Theme.u(8)
            readonly property real tile: (width - 2 * spacing) / 3
            ActionTile {
                width: parent.tile
                text: page.album && page.app.isSaved(page.app.albums, page.album.id) ? qsTr("Saved") : qsTr("Save")
                icon: page.album && page.app.isSaved(page.app.albums, page.album.id) ? "check" : "plus"
                onClicked: page.app.toggleAlbum(page.album)
            }
            ActionTile {
                width: parent.tile
                text: qsTr("Offline")
                icon: "download"
                onClicked: page.app.keepOffline(page.tracks)
            }
            ActionTile {
                width: parent.tile
                text: qsTr("Share")
                icon: "link"
                onClicked: page.app.share(page.album ? Object.assign({ kind: "album" }, page.album) : null)
            }
        }
        Item { width: 1; height: Theme.u(8) }
    }

    delegate: TrackRow {
        required property var modelData
        required property int index
        width: page.list.width
        inset: Theme.u(16)
        item: modelData
        app: page.app
        showCover: false
        number: modelData.number || index + 1
        onClicked: page.app.playTracks(page.tracks, index)
    }

    StateView {
        anchors.centerIn: parent
        width: parent.width - Theme.u(64)
        visible: page.loading || page.error.length > 0
        loading: page.loading
        icon: "warning"
        title: qsTr("Could not open the album")
        body: page.error
        actionText: qsTr("Try again")
        onAction: page.load()
    }
}
