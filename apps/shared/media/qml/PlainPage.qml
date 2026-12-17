import QtQuick
import Wild.Ui

// A page for the stack with a round back button and a title row, whose
// content is one scrolling list (ScrollList) rather than Page's column, so
// long results scroll smoothly and load more at the end.
Item {
    id: page
    property string title
    property Item pageStack
    property alias list: list
    property alias header: list.header
    property alias model: list.model
    property alias delegate: list.delegate
    property alias footer: list.footer
    property real bottomReserve: 0
    property bool canLoadMore: false
    property alias overlay: overlayHolder.data
    property alias trailing: trailingRow.data
    signal loadMore()
    signal back()

    onBack: if (pageStack && pageStack.depth > 1) pageStack.pop()

    Rectangle {
        anchors.fill: parent
        color: Theme.bgPage
    }

    ScrollList {
        id: list
        anchors.fill: parent
        anchors.topMargin: bar.height
        clip: true
        bottomMargin: Theme.u(24) + page.bottomReserve + Theme.bottomInset
        onContentYChanged: {
            if (page.canLoadMore && contentHeight > 0 && contentY + height > contentHeight - Theme.u(600)) {
                page.canLoadMore = false
                page.loadMore()
            }
        }
    }

    // The title row: 44 point round back button, 17 point title between.
    Rectangle {
        id: bar
        width: parent.width
        height: Theme.topInset + Theme.u(8 + 44 + 8)
        color: Theme.bgPage

        RoundButton {
            id: backButton
            x: Theme.u(16)
            y: Theme.topInset + Theme.u(8)
            icon: "back"
            Accessible.name: qsTr("Back")
            onClicked: page.back()
        }
        Label {
            anchors.left: backButton.right
            anchors.leftMargin: Theme.u(12)
            anchors.right: trailingRow.left
            anchors.rightMargin: Theme.u(8)
            anchors.verticalCenter: backButton.verticalCenter
            text: page.title
            size: 17
            weight: 600
            elide: Text.ElideRight
            opacity: list.contentY > Theme.u(60) || !list.headerItem ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        }
        Row {
            id: trailingRow
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(12)
            anchors.verticalCenter: backButton.verticalCenter
            spacing: Theme.u(4)
        }
    }

    Item {
        id: overlayHolder
        anchors.fill: parent
    }
}
