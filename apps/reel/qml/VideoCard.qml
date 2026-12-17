import QtQuick
import Wild.Ui
import WildReel
import "Fmt.js" as Fmt

// A video in the feed: the 16:9 picture with its length, then the title
// and the channel, as large as the screen allows.
Item {
    id: card
    property var video
    property var app
    signal clicked()

    height: thumb.height + info.height + Theme.u(12 + 22)
    Accessible.role: Accessible.Button
    Accessible.name: video.title

    Pressable {
        anchors.fill: parent
        anchors.margins: -Theme.u(6)
        radius: Theme.u(Theme.radiusCard)
        onClicked: card.clicked()
        onPressAndHold: card.app.askSave(card.video)
    }

    Cover {
        id: thumb
        width: parent.width
        height: Math.round(width * 9 / 16)
        corner: Theme.u(Theme.radiusThumb)
        source: card.video.thumb || ""

        Rectangle {
            readonly property string text: card.video.live ? qsTr("LIVE") : Fmt.duration(card.video.duration)
            visible: text.length > 0
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Theme.u(8)
            width: len.implicitWidth + Theme.u(12)
            height: Theme.u(22)
            radius: Theme.u(7)
            color: card.video.live ? "#c0392b" : Qt.rgba(0, 0, 0, 0.78)
            Label { id: len; anchors.centerIn: parent; text: parent.text; size: 12; weight: 600 }
        }
        Rectangle {
            visible: !!card.app.downloaded(card.video.id)
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: Theme.u(8)
            width: Theme.u(26)
            height: width
            radius: Theme.u(7)
            color: Qt.rgba(0, 0, 0, 0.78)
            Icon { anchors.centerIn: parent; name: "download"; size: 15; }
        }
    }

    Column {
        id: info
        anchors.top: thumb.bottom
        anchors.topMargin: Theme.u(12)
        width: parent.width
        spacing: Theme.u(3)
        Label {
            width: parent.width
            text: card.video.title
            size: 16
            weight: 600
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            lineHeight: Theme.u(21)
            lineHeightMode: Text.FixedHeight
        }
        Label {
            width: parent.width
            text: Fmt.join([card.video.channelName, Fmt.views(card.video.views),
                            card.video.publishedText || Fmt.ago(card.video.published)])
            size: 14
            color: Theme.textSecondary
            elide: Text.ElideRight
        }
    }
}
