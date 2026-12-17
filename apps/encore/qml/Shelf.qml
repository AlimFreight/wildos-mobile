import QtQuick
import Wild.Ui
import WildEncore

// A titled row of covers that scrolls sideways: 140 point covers, title and
// one line under each. Tapping opens the item; picked(index) replaces that
// for callers that want something else (playing from there, for songs).
Column {
    id: shelf
    property string title
    property var items: []
    property var app
    property bool round: false
    signal picked(int index)

    visible: items.length > 0
    spacing: Theme.u(10)
    bottomPadding: Theme.u(22)

    SectionHeader { x: Theme.u(22); text: shelf.title }

    ListView {
        id: strip
        width: parent.width
        height: Theme.u(140 + 8 + 20 + 18)
        orientation: ListView.Horizontal
        leftMargin: Theme.u(16)
        rightMargin: Theme.u(16)
        spacing: Theme.u(12)
        model: shelf.items
        boundsBehavior: Flickable.StopAtBounds
        delegate: Item {
            id: cell
            required property var modelData
            required property int index
            width: Theme.u(140)
            height: strip.height
            Accessible.role: Accessible.Button
            Accessible.name: modelData.title
            Cover {
                id: art
                width: parent.width
                height: width
                round: shelf.round || cell.modelData.kind === "artist"
                corner: Theme.u(Theme.radiusThumb)
                source: cell.modelData.thumb || ""
            }
            Label {
                anchors.top: art.bottom
                anchors.topMargin: Theme.u(8)
                width: parent.width
                horizontalAlignment: art.round ? Text.AlignHCenter : Text.AlignLeft
                text: cell.modelData.title
                size: 15
                weight: 500
                elide: Text.ElideRight
            }
            Label {
                anchors.top: art.bottom
                anchors.topMargin: Theme.u(8 + 20)
                width: parent.width
                visible: !art.round
                text: cell.modelData.artistName || (cell.modelData.year ? String(cell.modelData.year) : "")
                size: 13
                color: Theme.textSecondary
                elide: Text.ElideRight
            }
            Pressable {
                anchors.fill: parent
                radius: Theme.u(Theme.radiusThumb)
                onClicked: {
                    if (cell.modelData.kind === "track") shelf.picked(cell.index)
                    else shelf.app.openItem(cell.modelData)
                }
                onPressAndHold: if (cell.modelData.kind === "track") shelf.app.showActions(cell.modelData)
            }
        }
    }
}
