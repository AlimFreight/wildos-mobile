import QtQuick
import Wild.Ui

// The app title row from the Photos board: 32 point semibold title 56
// points under the status bar, with an optional pill button on the right.
Item {
    id: header
    property string title
    property string actionText
    signal actionClicked()

    height: Theme.topInset + Theme.u(56 + 40 + 10)

    Label {
        x: Theme.u(22)
        y: Theme.topInset + Theme.u(56)
        height: Theme.u(40)
        verticalAlignment: Text.AlignVCenter
        text: header.title
        size: 34
        weight: 600
        tracking: -0.015
        Accessible.role: Accessible.Heading
    }

    Rectangle {
        visible: header.actionText.length > 0
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(20)
        y: Theme.topInset + Theme.u(56)
        height: Theme.u(40)
        width: actionLabel.implicitWidth + Theme.u(32)
        radius: Theme.u(16)
        color: Theme.surface2
        border.color: Theme.border
        border.width: 1
        Accessible.role: Accessible.Button
        Accessible.name: header.actionText

        Label {
            id: actionLabel
            anchors.centerIn: parent
            text: header.actionText
            size: 15
            weight: 600
        }
        Pressable {
            anchors.fill: parent
            anchors.margins: -Theme.u(4)
            radius: Theme.u(16)
            onClicked: header.actionClicked()
        }
    }
}
