import QtQuick
import Wild.Ui
import WildEncore
import "Fmt.js" as Fmt

// A YouTube Music playlist: its cover, Play and Shuffle, then the songs.
PlainPage {
    id: page
    property var app
    property string playlistId
    property var info: null
    property var tracks: []
    property string next
    property string error
    property bool loading: true

    bottomReserve: app.playerReserve
    model: tracks
    canLoadMore: next.length > 0

    function load() {
        loading = true
        error = ""
        Engine.call({ op: "music_playlist", id: playlistId }, (r, err, kind) => {
            loading = false
            if (!r) { error = Fmt.problem(kind); return }
            info = r.playlist
            title = r.playlist.title
            tracks = r.items
            next = r.next || ""
        })
    }
    onLoadMore: Engine.call({ op: "more", next: next }, (r) => {
        if (!r) return
        tracks = tracks.concat(r.items)
        next = r.next || ""
    })
    Component.onCompleted: load()

    header: Column {
        width: page.list.width
        visible: page.info !== null
        spacing: Theme.u(4)
        Cover {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Theme.u(200)
            height: width
            corner: Theme.u(Theme.radiusCard)
            source: page.info ? page.info.thumb : ""
        }
        Item { width: 1; height: Theme.u(12) }
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            horizontalAlignment: Text.AlignHCenter
            text: page.info ? page.info.title : ""
            size: 22
            weight: 600
            wrapMode: Text.WordWrap
        }
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            horizontalAlignment: Text.AlignHCenter
            text: page.info ? Fmt.join([page.info.channelName, page.info.count ? Fmt.n(page.info.count, qsTr("%1 song"), qsTr("%1 songs")) : ""]) : ""
            size: 14
            color: Theme.textSecondary
        }
        Item { width: 1; height: Theme.u(12) }
        Row {
            x: Theme.u(16)
            width: parent.width - 2 * x
            spacing: Theme.u(8)
            Button {
                width: (parent.width - 2 * parent.spacing) / 3
                size: "medium"
                text: qsTr("Play")
                enabled: page.tracks.length > 0
                onClicked: page.app.playTracks(page.tracks, 0)
            }
            Button {
                width: (parent.width - 2 * parent.spacing) / 3
                size: "medium"
                style: "secondary"
                text: qsTr("Shuffle")
                enabled: page.tracks.length > 0
                onClicked: { page.app.playTracks(page.tracks, Math.floor(Math.random() * page.tracks.length)); page.app.shuffle() }
            }
            Button {
                width: (parent.width - 2 * parent.spacing) / 3
                size: "medium"
                style: "secondary"
                text: qsTr("Share")
                onClicked: page.app.share(Object.assign({ kind: "mplaylist" }, page.info))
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
        onClicked: page.app.playTracks(page.tracks, index)
    }

    StateView {
        anchors.centerIn: parent
        width: parent.width - Theme.u(64)
        visible: page.loading || page.error.length > 0
        loading: page.loading
        icon: "warning"
        title: qsTr("Could not open the playlist")
        body: page.error
        actionText: qsTr("Try again")
        onAction: page.load()
    }
}
