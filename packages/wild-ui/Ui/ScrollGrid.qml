import QtQuick

// A GridView with Android's stretch overscroll and optional pull to
// refresh, as ScrollList.
GridView {
    id: grid
    property bool refreshable: false
    property bool refreshing: false
    signal refresh()

    clip: true
    flickDeceleration: 1500
    maximumFlickVelocity: Theme.u(5000)

    Stretch { target: grid; always: grid.refreshable }
    RefreshControl {
        parent: grid
        target: grid
        active: grid.refreshable
        refreshing: grid.refreshing
        onRefresh: grid.refresh()
    }
}
