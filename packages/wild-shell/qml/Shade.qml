import QtQuick
import WildShell
import WildShell.Backend

// The pull-down's notifications (Pulldown board): a grabber, the title
// with Clear all, then the cards grouped by app; a group shows as a stack
// until it is tapped open. With no notifications only the grabber shows.
Item {
    id: shade
    // The pull-down is fully open: cards rise in.
    property bool shown: false
    // Room to leave at the bottom (the on-screen keyboard over a reply).
    property real bottomInset: 0
    // Lets the list scroll; off while it fits, so a drag on it moves the panel.
    readonly property bool scrolls: list.contentHeight > list.height + 1
    signal closeRequested()

    // The grabber (36 x 4, 35 percent white) over the title row: "Notifications"
    // 20pt semibold with a 36pt Clear all, 22pt in (Pulldown board).
    Rectangle {
        id: grabber
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.u(8)
        width: Theme.u(36)
        height: Theme.u(4)
        radius: Theme.u(2)
        color: Theme.textFaint
    }

    Item {
        id: header
        x: Theme.u(22)
        y: grabber.y + grabber.height + Theme.u(2 + 4)
        width: parent.width - Theme.u(44)
        height: Theme.u(36)
        visible: Notifications.count > 0

        Text {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            text: "Notifications"
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(20)
            font.weight: Theme.weight(Font.DemiBold)
        }

        PillButton {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            height: Theme.u(36)
            padding: Theme.u(14)
            fontSize: Theme.u(14)
            text: "Clear all"
            onClicked: Notifications.clearAll()
        }
    }

    ListView {
        id: list
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(10)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(12)
        anchors.rightMargin: Theme.u(12)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: shade.bottomInset
        Behavior on anchors.bottomMargin {
            NumberAnimation { duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        }
        // Each card carries its own 8pt gap, so a group's hidden cards
        // leave no space behind.
        spacing: 0
        clip: true
        interactive: shade.scrolls
        boundsBehavior: Flickable.StopAtBounds
        model: Notifications
        delegate: NotificationCard {
            width: list.width
            riseDelay: Math.max(0, Math.min(index, 4)) * 60
            shown: shade.shown
            onOpen: shade.closeRequested()
        }
        removeDisplaced: Transition {
            NumberAnimation { properties: "y"; duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        }
    }
}
