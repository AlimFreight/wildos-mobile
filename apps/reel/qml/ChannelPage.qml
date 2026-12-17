import QtQuick
import Wild.Ui
import WildReel
import "Fmt.js" as Fmt

// A channel: its banner, picture, name, Subscribe, and its videos (newest
// first) or playlists.
PlainPage {
    id: page
    property var app
    property string channelId
    property var channel: null
    property string view: "videos"
    property var videos: []
    property var lists: []
    property string next
    property string listsNext
    property string error
    property bool loading: true

    bottomReserve: app.playerReserve
    model: view === "videos" ? videos : lists
    canLoadMore: (view === "videos" ? next : listsNext).length > 0

    function load() {
        loading = true
        error = ""
        Engine.call({ op: "channel", id: channelId }, (r, err, kind) => {
            loading = false
            if (!r) { error = Fmt.problem(kind); return }
            channel = r.channel
            title = r.channel.title
            videos = r.items
            next = r.next || ""
        })
    }
    function loadLists() {
        if (lists.length > 0) return
        Engine.call({ op: "channel_playlists", id: channelId }, (r) => {
            if (!r) return
            lists = r.items
            listsNext = r.next || ""
        })
    }
    onLoadMore: {
        const token = view === "videos" ? next : listsNext
        if (!token) return
        Engine.call({ op: "more", next: token }, (r) => {
            if (!r) return
            if (view === "videos") { videos = videos.concat(r.items); next = r.next || "" }
            else { lists = lists.concat(r.items); listsNext = r.next || "" }
        })
    }
    Component.onCompleted: load()

    trailing: IconButton {
        name: "link"
        label: qsTr("Share")
        visible: page.channel !== null
        onClicked: page.app.share({ kind: "channel", id: page.channelId, title: page.channel.title, thumb: page.channel.thumb })
    }

    header: Column {
        width: page.list.width
        visible: page.channel !== null
        Cover {
            x: Theme.u(16)
            width: parent.width - 2 * x
            height: page.channel && page.channel.banner ? Math.round(width / 4) : 0
            visible: height > 0
            corner: Theme.u(Theme.radiusThumb)
            source: page.channel ? page.channel.banner || "" : ""
        }
        Item { width: 1; height: Theme.u(16) }
        Item {
            x: Theme.u(16)
            width: parent.width - 2 * x
            height: Theme.u(72)
            Cover {
                id: avatar
                width: Theme.u(72)
                height: width
                round: true
                source: page.channel ? page.channel.thumb || "" : ""
            }
            Column {
                anchors.left: avatar.right
                anchors.leftMargin: Theme.u(14)
                anchors.right: parent.right
                anchors.verticalCenter: avatar.verticalCenter
                spacing: Theme.u(2)
                Label {
                    width: parent.width
                    text: page.channel ? page.channel.title : ""
                    size: 22
                    weight: 600
                    elide: Text.ElideRight
                }
                Label {
                    width: parent.width
                    text: page.channel ? Fmt.join([page.channel.handle, Fmt.subscribers(page.channel.subscribers)]) : ""
                    size: 14
                    color: Theme.textSecondary
                    elide: Text.ElideRight
                }
            }
        }
        Item { width: 1; height: Theme.u(16) }
        Button {
            x: Theme.u(16)
            width: parent.width - 2 * x
            size: "medium"
            style: page.channel && page.app.isSubscribed(page.channel.id) ? "secondary" : "primary"
            text: page.channel && page.app.isSubscribed(page.channel.id) ? qsTr("Subscribed") : qsTr("Subscribe")
            onClicked: page.app.toggleSubscription(page.channel)
        }
        Item { width: 1; height: Theme.u(16) }
        SegmentedControl {
            x: Theme.u(16)
            width: parent.width - 2 * x
            options: [["videos", qsTr("Videos")], ["playlists", qsTr("Playlists")]]
            current: page.view
            onPicked: (v) => { page.view = v; if (v === "playlists") page.loadLists() }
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
        subtitle: modelData.kind === "playlist" ? (modelData.count ? Fmt.n(modelData.count, qsTr("%1 video"), qsTr("%1 videos")) : qsTr("Playlist"))
                : Fmt.join([Fmt.views(modelData.views), modelData.publishedText])
        badge: modelData.kind === "playlist" ? qsTr("Playlist") : modelData.live ? qsTr("LIVE") : Fmt.duration(modelData.duration)
        onClicked: modelData.kind === "playlist" ? page.app.openPlaylist(modelData.id, modelData.title)
                                                 : page.app.watchVideo(Object.assign({ channelName: page.channel.title, channelId: page.channelId }, modelData), [])
        onPressAndHold: if (modelData.kind === "video") page.app.askSave(modelData)
    }

    StateView {
        anchors.centerIn: parent
        width: parent.width - Theme.u(64)
        visible: page.loading || page.error.length > 0
        loading: page.loading
        icon: "warning"
        title: qsTr("Could not open the channel")
        body: page.error
        actionText: qsTr("Try again")
        onAction: page.load()
    }
}
