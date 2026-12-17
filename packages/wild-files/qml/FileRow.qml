import QtQuick
import Wild.Ui

// A file or folder as a list row on its own slab, drawn the way ListGroup
// draws its rows (#1a1d23, 16 point outer corners, 4 inside, 3 apart) so a
// long folder can scroll in a ListView: a 40 point thumbnail or line icon,
// the name over the date, and the size or item count on the right. While
// selecting, the selection mark takes the right side.
Item {
    id: row
    property var app
    property string path
    property string name
    property string kind: "file"
    property string detail
    property string value
    property bool thumb: false
    // A place on Home names its own icon.
    property string iconKey: kind
    property bool first: true
    property bool last: true
    property bool selecting: false
    property bool picked: false
    // Side margins inside the row: a ListView puts its rows at x 0.
    property real inset: 0
    signal clicked()
    signal pressAndHold()

    readonly property real slabHeight: Theme.u(68)

    width: parent ? parent.width : implicitWidth
    height: slabHeight + (last ? 0 : Theme.u(3))
    Accessible.role: Accessible.Button
    Accessible.name: name
    Accessible.selected: picked

    Rectangle {
        id: slab
        x: row.inset
        width: parent.width - 2 * row.inset
        height: row.slabHeight
        color: Theme.card
        topLeftRadius: Theme.u(row.first ? 16 : 4)
        topRightRadius: Theme.u(row.first ? 16 : 4)
        bottomLeftRadius: Theme.u(row.last ? 16 : 4)
        bottomRightRadius: Theme.u(row.last ? 16 : 4)

        Pressable {
            anchors.fill: parent
            radius: Theme.u(4)
            onClicked: row.clicked()
            onPressAndHold: row.pressAndHold()
        }

        Item {
            id: lead
            x: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(40)
            height: width

            Icon {
                anchors.centerIn: parent
                visible: !picture.visible
                path: row.app ? row.app.kindIcon(row.iconKey) : ""
                size: 24
                strokeWidth: 1.8
                color: row.kind === "folder" ? Theme.accentText : Theme.textPrimary
            }
            RoundedImage {
                id: picture
                anchors.fill: parent
                visible: row.thumb && status === Image.Ready
                radius: Theme.u(10)
                source: row.thumb && row.app ? row.app.thumb(row.path) : ""
                sourceSize: Qt.size(160, 160)
            }
        }

        Column {
            anchors.left: lead.right
            anchors.leftMargin: Theme.u(14)
            anchors.right: trailing.left
            anchors.rightMargin: Theme.u(12)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(2)
            Label {
                width: parent.width
                text: row.name
                size: Theme.typeRow
                weight: 500
                elide: Text.ElideMiddle
            }
            Label {
                width: parent.width
                visible: text.length > 0
                text: row.detail
                size: Theme.typeSecondary
                color: Theme.textSecondary
                elide: Text.ElideRight
            }
        }

        Item {
            id: trailing
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            width: row.selecting ? Theme.u(24) : valueLabel.implicitWidth
            height: Theme.u(24)

            Label {
                id: valueLabel
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: !row.selecting
                text: row.value
                size: Theme.typeValue
                color: Theme.textSecondary
            }

            // As on Photos' grid: an empty ring, or the accent with a tick.
            Rectangle {
                anchors.fill: parent
                visible: row.selecting && !row.picked
                radius: width / 2
                color: "transparent"
                border.color: Theme.textSecondary
                border.width: Theme.u(1.5)
            }
            AccentFill {
                anchors.fill: parent
                visible: row.selecting && row.picked
            }
            Icon {
                anchors.centerIn: parent
                visible: row.selecting && row.picked
                name: "check"
                size: 16
                color: Theme.accentInk
            }
        }
    }
}
