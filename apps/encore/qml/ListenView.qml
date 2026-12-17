import QtQuick
import Wild.Ui
import WildEncore
import "Fmt.js" as Fmt
import "MediaIcons.js" as MI

// The first tab: songs you played lately, the artists and albums you keep,
// and new albums on YouTube Music. Nothing here is personalised by
// YouTube; "lately" is this phone's own list.
Page {
    id: listen
    property var app
    property bool active: false
    property var newAlbums: Store.load("new-albums", [])
    property bool loading: false
    property real fetchedAt: 0
    signal searchRequested()

    headerStyle: "none"
    background: Theme.bgApp
    bottomPadding: 24 + app.playerReserve / Theme.u(1)
    refreshable: true
    refreshing: loading
    onRefresh: load()

    function load() {
        loading = true
        Engine.call({ op: "music_new" }, (r) => {
            loading = false
            fetchedAt = Date.now()
            if (!r) return
            newAlbums = r.items.slice(0, 20)
            Store.save("new-albums", newAlbums)
        })
    }
    onActiveChanged: if (active && Date.now() - fetchedAt > 60 * 60 * 1000) load()

    LargeHeader { width: parent.width; title: qsTr("Listen") }

    StateView {
        x: Theme.u(32)
        width: parent.width - 2 * x
        visible: listen.app.recent.length === 0 && listen.app.liked.length === 0 && listen.newAlbums.length === 0
        loading: listen.loading
        iconPath: MI.note
        title: qsTr("Find something to play")
        body: qsTr("Search for a song, an album or an artist. What you play and keep stays on this phone.")
        actionText: qsTr("Search")
        onAction: listen.searchRequested()
        topPadding: Theme.u(60)
    }

    Shelf {
        width: parent.width
        title: qsTr("Played lately")
        items: listen.app.recent.slice(0, 12)
        app: listen.app
        onPicked: (i) => listen.app.playTracks(listen.app.recent.slice(i), 0)
    }
    Shelf {
        width: parent.width
        title: qsTr("Your artists")
        items: listen.app.artists
        app: listen.app
        round: true
    }
    Shelf {
        width: parent.width
        title: qsTr("Your albums")
        items: listen.app.albums
        app: listen.app
    }
    Shelf {
        width: parent.width
        title: qsTr("New albums")
        items: listen.newAlbums
        app: listen.app
    }
}
