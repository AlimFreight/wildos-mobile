import QtQuick
import Wild.Ui
import WildEncore
import "Fmt.js" as Fmt
import "MediaIcons.js" as MI

// An artist: their picture, Follow and Radio, top songs, albums and
// singles, playlists and similar artists.
Page {
    id: page
    property var app
    property string artistId
    property var artist: null
    property var tracks: []
    property var albums: []
    property var lists: []
    property var similar: []
    property string error
    property bool loading: true

    title: artist ? artist.title : ""
    headerStyle: "nav"
    bottomPadding: 24 + app.playerReserve / Theme.u(1)

    function load() {
        loading = true
        error = ""
        Engine.call({ op: "music_artist", id: artistId }, (r, err, kind) => {
            loading = false
            if (!r) { error = Fmt.problem(kind); return }
            artist = r.artist
            tracks = r.tracks
            albums = r.albums
            lists = r.playlists
            similar = r.similar
        })
    }
    Component.onCompleted: load()

    Cover {
        anchors.horizontalCenter: parent.horizontalCenter
        visible: page.artist !== null
        width: Theme.u(180)
        height: width
        round: true
        source: page.artist ? page.artist.thumb : ""
    }
    Gap { size: 14; visible: page.artist !== null }
    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        visible: page.artist !== null
        horizontalAlignment: Text.AlignHCenter
        text: page.artist ? page.artist.title : ""
        size: 28
        weight: 600
        wrapMode: Text.WordWrap
    }
    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        visible: text.length > 0
        horizontalAlignment: Text.AlignHCenter
        text: page.artist ? Fmt.subscribers(page.artist.subscribers) : ""
        size: 14
        color: Theme.textSecondary
    }
    Gap { size: 14; visible: page.artist !== null }
    Row {
        x: Theme.u(16)
        width: parent.width - 2 * x
        visible: page.artist !== null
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
            text: page.artist && page.app.isSaved(page.app.artists, page.artist.id) ? qsTr("Following") : qsTr("Follow")
            onClicked: page.app.toggleArtist(page.artist)
        }
    }
    Gap { size: 8; visible: page.tracks.length > 0 }
    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        visible: page.tracks.length > 0
        size: "medium"
        style: "secondary"
        text: qsTr("Radio from %1").arg(page.artist ? page.artist.title : "")
        onClicked: page.app.startRadio(page.tracks[0])
    }

    Gap { size: 22; visible: page.tracks.length > 0 }
    SectionHeader { x: Theme.u(22); visible: page.tracks.length > 0; text: qsTr("Top songs") }
    Gap { size: 6; visible: page.tracks.length > 0 }
    Column {
        x: Theme.u(16)
        width: parent.width - 2 * x
        Repeater {
            model: page.tracks
            delegate: TrackRow {
                required property var modelData
                required property int index
                width: parent.width
                item: modelData
                app: page.app
                onClicked: page.app.playTracks(page.tracks, index)
            }
        }
    }
    Gap { size: 16 }
    Shelf {
        width: parent.width
        title: qsTr("Albums and singles")
        items: page.albums
        app: page.app
    }
    Shelf {
        width: parent.width
        title: qsTr("Playlists")
        items: page.lists
        app: page.app
    }
    Shelf {
        width: parent.width
        title: qsTr("Fans also like")
        items: page.similar
        app: page.app
        round: true
    }

    StateView {
        x: Theme.u(32)
        width: parent.width - 2 * x
        visible: page.loading || page.error.length > 0
        topPadding: Theme.u(120)
        loading: page.loading
        icon: "warning"
        title: qsTr("Could not open the artist")
        body: page.error
        actionText: qsTr("Try again")
        onAction: page.load()
    }
}
