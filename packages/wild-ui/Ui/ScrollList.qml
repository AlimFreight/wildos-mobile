import QtQuick

// A ListView with Android's stretch overscroll and, when refreshable, pull
// to refresh. Use it for every scrolling list in a Wild OS app.
ListView {
    id: list
    property bool refreshable: false
    property bool refreshing: false
    signal refresh()

    clip: true
    flickDeceleration: 1500
    maximumFlickVelocity: Theme.u(5000)

    Stretch { target: list; always: list.refreshable }
    RefreshControl {
        parent: list
        target: list
        active: list.refreshable
        refreshing: list.refreshing
        onRefresh: list.refresh()
    }
}
