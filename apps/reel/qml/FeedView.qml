import QtQuick
import Wild.Ui
import WildReel
import "Fmt.js" as Fmt
import "MediaIcons.js" as MI

// New videos from the channels you follow, newest first. Built on the
// phone from each channel's public RSS file; YouTube never sees a list of
// what you follow, only one anonymous request per channel.
Item {
    id: feed
    property var app
    property bool active: false
    property var items: Store.load("feed-cache", [])
    property var failed: []
    property bool loading: false
    property real fetchedAt: 0
    signal findChannels()

    function refresh() {
        if (app.subscriptions.length === 0) {
            items = []
            return
        }
        loading = true
        Engine.call({ op: "feed", ids: app.subscriptions.map(s => s.id) }, (r, error, kind) => {
            loading = false
            fetchedAt = Date.now()
            if (!r) {
                app.toast(Fmt.problem(kind))
                return
            }
            items = r.items.slice(0, 300)
            failed = r.failed
            Store.save("feed-cache", items)
        })
    }

    onActiveChanged: if (active && Date.now() - fetchedAt > 15 * 60 * 1000) refresh()
    Connections {
        target: feed.app
        function onSubscriptionsChanged() { if (feed.active) feed.refresh(); else feed.fetchedAt = 0 }
    }

    ScrollList {
        id: list
        anchors.fill: parent
        model: feed.items
        refreshable: true
        refreshing: feed.loading
        onRefresh: feed.refresh()
        bottomMargin: Theme.u(24) + feed.app.playerReserve
        header: Column {
            width: list.width
            LargeHeader { width: parent.width; title: qsTr("Subscriptions") }
            Label {
                x: Theme.u(22)
                width: parent.width - 2 * x
                visible: feed.failed.length > 0
                text: Fmt.n(feed.failed.length, qsTr("%1 channel did not answer. Pull to try again."), qsTr("%1 channels did not answer. Pull to try again."))
                size: 14
                color: Theme.textSecondary
                bottomPadding: Theme.u(10)
            }
        }
        delegate: Item {
            id: cell
            required property var modelData
            width: list.width
            height: card.height
            VideoCard {
                id: card
                x: Theme.u(16)
                width: parent.width - 2 * x
                video: cell.modelData
                app: feed.app
                onClicked: feed.app.watchVideo(cell.modelData, [])
            }
        }
    }

    StateView {
        anchors.centerIn: parent
        width: parent.width - Theme.u(64)
        visible: feed.items.length === 0
        loading: feed.loading
        iconPath: MI.feed
        title: feed.app.subscriptions.length === 0 ? qsTr("Follow channels here") : qsTr("Nothing new yet")
        body: feed.app.subscriptions.length === 0
            ? qsTr("Subscribe to a channel and its new videos show up here. Your subscriptions stay on this phone.")
            : qsTr("Pull down to check again.")
        actionText: feed.app.subscriptions.length === 0 ? qsTr("Find channels") : ""
        onAction: feed.findChannels()
    }
}
