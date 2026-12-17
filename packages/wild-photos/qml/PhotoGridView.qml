import QtQuick
import QtQuick.Effects
import Wild.Ui
import WildPhotos.Backend

// Photos by day: a 15 point heading with the count on the right, then
// square thumbnails three across with 2 point gaps (Photos board).
ListView {
    id: list
    property var home
    property alias album: grid.album
    property alias query: grid.query
    readonly property alias photos: grid.photos
    readonly property real cell: (width - Theme.u(4)) / 3

    clip: true
    boundsBehavior: Flickable.DragOverBounds
    pressDelay: 60
    cacheBuffer: Math.max(0, height)
    reuseItems: true

    model: PhotoGrid {
        id: grid
        library: Library
        columns: 3
    }

    function open(index, item) {
        const p = item.mapToItem(null, 0, 0)
        home.app.openViewer(grid.photos, index, Qt.rect(p.x, p.y, item.width, item.height))
    }

    delegate: Item {
        id: row
        required property int index
        required property string kind
        required property string title
        required property string detail
        required property var paths
        required property int first
        required property bool sectionStart

        width: list.width
        height: kind === "header"
            ? Theme.u(index === 0 ? 6 : 16) + headerLabel.height + Theme.u(8)
            : list.cell + (sectionStart ? 0 : Theme.u(2))

        Label {
            id: headerLabel
            visible: row.kind === "header"
            x: Theme.u(22)
            y: Theme.u(row.index === 0 ? 6 : 16)
            text: row.title
            size: 15
            weight: 600
            Accessible.role: Accessible.Heading
        }
        Label {
            visible: row.kind === "header" && row.detail.length > 0
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(22)
            anchors.baseline: headerLabel.baseline
            text: row.detail
            size: 13
            color: Theme.textSecondary
        }

        Row {
            visible: row.kind === "photos"
            y: row.sectionStart ? 0 : Theme.u(2)
            spacing: Theme.u(2)
            Repeater {
                model: row.kind === "photos" ? row.paths : []
                delegate: Rectangle {
                    id: cellItem
                    required property string modelData
                    required property int index
                    readonly property int photoIndex: row.first + index
                    readonly property bool picked: list.home && list.home.selected[modelData] === true
                    readonly property bool video: Library.isVideo(modelData)
                    width: list.cell
                    height: list.cell
                    color: Theme.surface2
                    Accessible.role: Accessible.Button
                    Accessible.name: video ? qsTr("Video %1").arg(photoIndex + 1) : qsTr("Photo %1").arg(photoIndex + 1)

                    Image {
                        id: picture
                        anchors.fill: parent
                        source: "image://thumb/" + encodeURIComponent(cellItem.modelData)
                        sourceSize: Qt.size(384, 384)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        opacity: status === Image.Ready ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: Theme.ms(180) } }
                        scale: cellItem.picked ? 0.9 : 1
                        Behavior on scale { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtBounce.spring; damping: Theme.qtBounce.damping; epsilon: 0.001 } }
                    }

                    // A video: a white play mark in the corner the selection
                    // mark leaves free, with a shadow so it reads on light pictures.
                    Item {
                        visible: cellItem.video
                        anchors.left: parent.left
                        anchors.bottom: parent.bottom
                        anchors.margins: Theme.u(8)
                        width: Theme.u(24)
                        height: width
                        Icon {
                            id: playMark
                            anchors.centerIn: parent
                            path: "M8 5.5v13l10.5-6.5z"
                            size: 16
                            filled: true
                            color: "#ffffff"
                            visible: false
                        }
                        MultiEffect {
                            anchors.fill: playMark
                            source: playMark
                            shadowEnabled: true
                            shadowColor: "#000000"
                            shadowOpacity: 0.5
                            shadowBlur: 0.6
                            shadowVerticalOffset: 1
                        }
                    }

                    // Selection mark: empty ring, or the accent with a tick.
                    Item {
                        visible: list.home && list.home.selecting
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: Theme.u(8)
                        width: Theme.u(24)
                        height: width
                        Rectangle {
                            anchors.fill: parent
                            radius: width / 2
                            color: Qt.rgba(0, 0, 0, 0.25)
                            border.color: "#ffffff"
                            border.width: Theme.u(1.5)
                            visible: !cellItem.picked
                        }
                        AccentFill {
                            anchors.fill: parent
                            visible: cellItem.picked
                        }
                        Icon {
                            anchors.centerIn: parent
                            visible: cellItem.picked
                            name: "check"
                            size: 16
                            color: Theme.accentInk
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            if (list.home.selecting) list.home.toggleSelected(cellItem.modelData)
                            else list.open(cellItem.photoIndex, cellItem)
                        }
                        onPressAndHold: {
                            list.home.selecting = true
                            if (!cellItem.picked) list.home.toggleSelected(cellItem.modelData)
                        }
                    }
                }
            }
        }
    }
}
