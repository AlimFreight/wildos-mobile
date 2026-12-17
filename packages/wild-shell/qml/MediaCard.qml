import QtQuick
import WildShell
import WildShell.Backend

// Medium music widget (Home board v3): 76pt, radius 14. Art (52pt, radius
// 14), the title over a progress line, then previous, play / pause (48pt,
// white) and next. Fed by MPRIS (Media).
Card {
    id: card
    property string title
    property string detail
    property real progress: 0
    property bool playing: false
    property string artUrl
    // Nothing playing: the title and line say so, and only play shows,
    // which opens Music.
    property bool idle: false
    signal toggle()
    signal previous()
    signal next()
    signal open()

    radius: Theme.radiusControl
    height: Theme.u(76)

    // A pointer handler, so a swipe up that starts here still reaches home.
    TapHandler { onTapped: card.open() }

    ArtBlob {
        id: art
        x: Theme.u(12)
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.u(52)
        height: width
        radius: Theme.u(14)
        source: card.artUrl
    }

    Column {
        anchors.left: art.right
        anchors.leftMargin: Theme.u(14)
        anchors.right: buttons.left
        anchors.rightMargin: Theme.u(14)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(6)
        Text {
            width: parent.width
            text: card.title
            elide: Text.ElideRight
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(16)
            font.weight: Theme.weight(Font.DemiBold)
        }
        Text {
            width: parent.width
            visible: card.idle
            text: card.detail
            elide: Text.ElideRight
            color: Theme.textSecondary
            font.family: Theme.fontUi
            font.weight: Theme.weight(Font.Normal)
            font.pixelSize: Theme.u(13)
        }
        Rectangle {
            width: parent.width
            visible: !card.idle
            height: Theme.u(4)
            radius: Theme.u(2)
            color: Theme.surface4
            Rectangle {
                width: parent.width * Math.max(0, Math.min(1, card.progress))
                height: parent.height
                radius: parent.radius
                color: Theme.textPrimary
            }
        }
    }

    Row {
        id: buttons
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(12)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(14)

        Item {
            width: Theme.u(36)
            height: width
            anchors.verticalCenter: parent.verticalCenter
            visible: !card.idle
            Glyph {
                anchors.centerIn: parent
                size: Theme.u(18)
                filled: true
                path: "M19 4 9 12l10 8zM5.8 5h1a.8.8 0 0 1 .8.8v12.4a.8.8 0 0 1 -.8 .8h-1a.8.8 0 0 1 -.8 -.8v-12.4a.8.8 0 0 1 .8 -.8z"
            }
            MouseArea { anchors.fill: parent; onClicked: card.previous() }
        }
        Rectangle {
            width: Theme.u(48)
            height: width
            radius: Theme.cornerFor(width)
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.textPrimary
            Glyph {
                anchors.centerIn: parent
                size: Theme.u(16)
                filled: true
                color: Theme.onPrimary
                path: card.playing
                    ? "M6.5 4h2a1.5 1.5 0 0 1 1.5 1.5v13a1.5 1.5 0 0 1 -1.5 1.5h-2a1.5 1.5 0 0 1 -1.5 -1.5v-13a1.5 1.5 0 0 1 1.5 -1.5zM15.5 4h2a1.5 1.5 0 0 1 1.5 1.5v13a1.5 1.5 0 0 1 -1.5 1.5h-2a1.5 1.5 0 0 1 -1.5 -1.5v-13a1.5 1.5 0 0 1 1.5 -1.5z"
                    : "M7 4.5v15a1 1 0 0 0 1.5 .9l12 -7.5a1 1 0 0 0 0 -1.8l-12 -7.5a1 1 0 0 0 -1.5 .9z"
            }
            MouseArea { anchors.fill: parent; onClicked: card.toggle() }
        }
        Item {
            width: Theme.u(36)
            height: width
            anchors.verticalCenter: parent.verticalCenter
            visible: !card.idle
            Glyph {
                anchors.centerIn: parent
                size: Theme.u(18)
                filled: true
                path: "M5 4l10 8-10 8zM17.2 5h1a.8.8 0 0 1 .8.8v12.4a.8.8 0 0 1 -.8 .8h-1a.8.8 0 0 1 -.8 -.8v-12.4a.8.8 0 0 1 .8 -.8z"
            }
            MouseArea { anchors.fill: parent; onClicked: card.next() }
        }
    }
}
