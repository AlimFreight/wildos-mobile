import QtQuick
import QtQuick.Effects
import Wild.Ui
import WildStore

// The app's own screenshots, 150 high with radius 16, no border, and
// 10 points between them, scrolling sideways. Each keeps its shape: phone
// screenshots come out about as narrow as the board's tiles, desktop ones
// wider. Until an image arrives its tile is an empty card.
ListView {
    id: strip
    property var shots: []
    signal opened(int index)

    implicitHeight: Theme.u(150)
    orientation: ListView.Horizontal
    spacing: Theme.u(10)
    leftMargin: Theme.u(16)
    rightMargin: Theme.u(16)
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    model: shots

    delegate: Item {
        id: tile
        required property var modelData
        required property int index
        readonly property real ratio: modelData.width > 0 && modelData.height > 0
                                      ? modelData.width / modelData.height : 88 / 150
        height: strip.height
        width: Math.round(Math.min(Math.max(height * ratio, Theme.u(88)), Theme.u(280)))

        Rectangle {
            anchors.fill: parent
            radius: Theme.u(16)
            color: Theme.surface1
        }

        Image {
            id: image
            anchors.fill: parent
            source: tile.modelData.thumb
            sourceSize.height: height * 2
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            visible: false
            layer.enabled: true
        }
        Rectangle {
            id: mask
            anchors.fill: parent
            radius: Theme.u(16)
            visible: false
            layer.enabled: true
        }
        MultiEffect {
            anchors.fill: parent
            source: image
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
            visible: image.status === Image.Ready
        }
        Rectangle {
            anchors.fill: parent
            radius: Theme.u(16)
            color: "transparent"
        }
        Pressable {
            anchors.fill: parent
            radius: Theme.u(16)
            onClicked: strip.opened(tile.index)
        }
    }
}
