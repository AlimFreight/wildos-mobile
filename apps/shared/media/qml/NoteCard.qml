import QtQuick
import Wild.Ui

// The privacy note under the library: shield, then one or two lines of
// secondary text, on a #17181b card with a #2f3033 border.
Rectangle {
    id: note
    property string text

    height: row.height + Theme.u(28)
    radius: Theme.u(22)
    color: Theme.surface1
    border.color: Theme.border
    border.width: 1

    Row {
        id: row
        x: Theme.u(16)
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width - 2 * x
        spacing: Theme.u(12)
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            name: "shield"
            size: 22
            color: Theme.shield
        }
        Label {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - Theme.u(22 + 12)
            text: note.text
            size: 14
            lineHeight: Theme.u(20)
            lineHeightMode: Text.FixedHeight
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
        }
    }
}
