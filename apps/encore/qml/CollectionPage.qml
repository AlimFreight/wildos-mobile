import QtQuick
import Wild.Ui
import WildEncore

// Saved albums or followed artists, as a grid of covers.
Item {
    id: page
    property var app
    property Item pageStack
    property string source: "albums"
    readonly property var items: source === "albums" ? app.albums : app.artists
    signal back()
    onBack: if (pageStack && pageStack.depth > 1) pageStack.pop()

    Rectangle { anchors.fill: parent; color: Theme.bgPage }

    ScrollGrid {
        id: grid
        anchors.fill: parent
        anchors.topMargin: Theme.topInset + Theme.u(60)
        leftMargin: Theme.u(16)
        rightMargin: Theme.u(4)
        bottomMargin: Theme.u(24) + page.app.playerReserve
        cellWidth: (width - Theme.u(16 + 4)) / 2
        cellHeight: cellWidth - Theme.u(12) + Theme.u(8 + 20 + 18 + 16)
        model: page.items
        header: Label {
            x: Theme.u(6)
            text: page.source === "albums" ? qsTr("Albums") : qsTr("Artists")
            size: 22
            weight: 600
            bottomPadding: Theme.u(14)
        }
        delegate: Item {
            id: cell
            required property var modelData
            width: grid.cellWidth
            height: grid.cellHeight
            Cover {
                id: art
                width: parent.width - Theme.u(12)
                height: width
                round: page.source === "artists"
                source: cell.modelData.thumb || ""
            }
            Label {
                anchors.top: art.bottom
                anchors.topMargin: Theme.u(8)
                width: art.width
                horizontalAlignment: art.round ? Text.AlignHCenter : Text.AlignLeft
                text: cell.modelData.title
                size: 15
                weight: 500
                elide: Text.ElideRight
            }
            Label {
                anchors.top: art.bottom
                anchors.topMargin: Theme.u(28)
                width: art.width
                visible: !art.round
                text: cell.modelData.artistName || ""
                size: 13
                color: Theme.textSecondary
                elide: Text.ElideRight
            }
            Pressable {
                anchors.fill: art
                radius: art.radius
                onClicked: page.app.openItem(cell.modelData)
            }
        }
    }

    Rectangle {
        width: parent.width
        height: Theme.topInset + Theme.u(60)
        color: Theme.bgPage
        RoundButton {
            x: Theme.u(16)
            y: Theme.topInset + Theme.u(8)
            icon: "back"
            Accessible.name: qsTr("Back")
            onClicked: page.back()
        }
    }

    StateView {
        anchors.centerIn: parent
        width: parent.width - Theme.u(64)
        visible: page.items.length === 0
        icon: page.source === "albums" ? "folder" : "person"
        title: page.source === "albums" ? qsTr("No albums saved") : qsTr("No artists followed")
        body: page.source === "albums" ? qsTr("Open an album and tap Save.") : qsTr("Open an artist and tap Follow.")
    }
}
