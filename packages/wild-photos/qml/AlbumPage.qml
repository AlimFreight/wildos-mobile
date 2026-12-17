import QtQuick
import Wild.Ui
import WildPhotos.Backend

// One album, pushed from Albums: back button and title, then its photos.
// Selecting here brings up the same Share and Delete bar as Library; Back
// ends the selection before it leaves the album.
Item {
    id: page
    property var home
    property Item pageStack
    property string albumName

    function back() {
        if (home.selecting) home.endSelection()
        else pageStack.pop()
    }

    Component.onCompleted: home.albumGrid = grid
    Component.onDestruction: {
        if (home.albumGrid === grid) home.albumGrid = null
        home.endSelection()
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    PageHeader {
        id: header
        y: Theme.topInset
        width: parent.width
        title: page.albumName
        style: "title"
        showBack: true
        onBack: page.back()
    }

    PhotoGridView {
        id: grid
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(8)
        anchors.bottom: bottomBar.visible ? bottomBar.top : parent.bottom
        home: page.home
        album: page.albumName
    }

    // As on Home: border-top #1d1f21, 58 high.
    Rectangle {
        id: bottomBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(58) + 1 + Theme.u(Theme.bottomInset > 0 ? 17 : 4)
        color: Theme.bgApp
        visible: page.home.selecting

        Rectangle {
            width: parent.width
            height: 1
            color: Theme.surface2
        }
        SelectionBar {
            x: Theme.u(20)
            y: 1
            width: parent.width - 2 * x
            home: page.home
            photos: grid.photos
        }
    }
}
