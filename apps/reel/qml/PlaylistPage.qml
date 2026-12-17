import QtQuick
import Wild.Ui
import WildReel
import "Fmt.js" as Fmt

// A YouTube playlist: Play all, then its videos in order. Playing from here
// plays the rest of the list after the video picked.
PlainPage {
    id: page
    property var app
    property string playlistId
    property var info: null
    property var items: []
    property string next
    property string error
    property bool loading: true

    bottomReserve: app.playerReserve
    model: items
    canLoadMore: next.length > 0

    function load() {
        loading = true
        error = ""
        Engine.call({ op: "playlist", id: playlistId }, (r, err, kind) => {
            loading = false
            if (!r) { error = Fmt.problem(kind); return }
            info = r.playlist
            title = r.playlist.title
            items = r.items
            next = r.next || ""
        })
    }
    onLoadMore: Engine.call({ op: "more", next: next }, (r) => {
        if (!r) return
        items = items.concat(r.items)
        next = r.next || ""
    })
    Component.onCompleted: load()

    trailing: IconButton {
        name: "link"
        label: qsTr("Share")
        visible: page.info !== null
        onClicked: page.app.share({ kind: "playlist", id: page.playlistId, title: page.info.title, thumb: page.info.thumb })
    }

    header: Column {
        width: page.list.width
        visible: page.info !== null
        spacing: Theme.u(4)
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            text: page.info ? page.info.title : ""
            size: 22
            weight: 600
            wrapMode: Text.WordWrap
        }
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            text: page.info ? Fmt.join([page.info.channelName, Fmt.n(page.info.count, qsTr("%1 video"), qsTr("%1 videos"))]) : ""
            size: 14
            color: Theme.textSecondary
        }
        Item { width: 1; height: Theme.u(12) }
        Button {
            x: Theme.u(16)
            width: parent.width - 2 * x
            size: "medium"
            text: qsTr("Play all")
            enabled: page.items.length > 0
            onClicked: page.app.watchVideo(page.items[0], page.items)
        }
        Item { width: 1; height: Theme.u(12) }
    }

    delegate: MediaRow {
        required property var modelData
        required property int index
        width: page.list.width
        inset: Theme.u(16)
        wide: true
        thumb: modelData.thumb || ""
        title: modelData.title
        subtitle: modelData.channelName || ""
        badge: Fmt.duration(modelData.duration)
        onClicked: page.app.watchVideo(modelData, page.items)
        onPressAndHold: page.app.askSave(modelData)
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
