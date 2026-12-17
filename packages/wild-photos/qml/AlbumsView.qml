import QtQuick
import Wild.Ui
import WildPhotos.Backend

// Albums: one per folder in Pictures, two across.
Item {
    id: view
    property var home

    LargeHeader {
        id: header
        width: parent.width
        title: qsTr("Albums")
    }

    GridView {
        id: grid
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(4)
        topMargin: Theme.u(6)
        clip: true
        cellWidth: (view.width - Theme.u(32)) / 2 + Theme.u(12)
        cellHeight: cellWidth - Theme.u(12) + Theme.u(56)
        model: AlbumModel { id: albums; library: Library }
        delegate: Item {
            id: album
            required property string name
            required property int count
            required property string cover
            width: grid.cellWidth
            height: grid.cellHeight
            Accessible.role: Accessible.Button
            Accessible.name: name

            RoundedImage {
                id: coverImage
                width: grid.cellWidth - Theme.u(12)
                height: width
                radius: Theme.u(Theme.radiusThumb)
                source: "image://thumb/" + encodeURIComponent(album.cover)
                sourceSize: Qt.size(384, 384)
            }
            Label {
                y: coverImage.height + Theme.u(8)
                width: coverImage.width
                text: album.name
                size: 15
                weight: 600
                elide: Text.ElideRight
            }
            Label {
                y: coverImage.height + Theme.u(28)
                text: album.count === 1 ? qsTr("1 photo") : qsTr("%1 photos").arg(album.count)
                size: 13
                color: Theme.textSecondary
            }
            Pressable {
                width: coverImage.width
                height: parent.height - Theme.u(8)
                radius: Theme.u(Theme.radiusThumb)
                onClicked: view.home.pageStack.push(albumPage, { albumName: album.name })
            }
        }
    }

    Label {
        visible: albums.count === 0 && !Library.loading
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(120)
        text: qsTr("No albums yet")
        size: 17
        color: Theme.textSecondary
    }

    Component {
        id: albumPage
        AlbumPage { home: view.home }
    }
}
