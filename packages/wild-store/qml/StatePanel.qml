import QtQuick
import Wild.Ui
import WildStore

// A full-width card for a state with nothing else to show: offline, an
// error, no results, nothing to update. A 44 point icon, an 18 point title,
// a 14 point body and an optional button that says what it does.
Rectangle {
    id: panel
    property string icon: "info"
    property color iconColor: Theme.shield
    property string title
    property string body
    property string action
    property bool busy: false
    signal triggered()

    implicitHeight: column.implicitHeight + 2 * Theme.u(22)
    radius: Theme.u(22)
    color: Theme.card

    Column {
        id: column
        x: Theme.u(20)
        y: Theme.u(22)
        width: parent.width - 2 * x
        spacing: Theme.u(8)

        Icon {
            name: panel.icon
            size: 30
            color: panel.iconColor
        }
        Item { width: 1; height: Theme.u(2) }
        Label {
            width: parent.width
            text: panel.title
            size: Theme.typeCardTitle
            weight: 600
            wrapMode: Text.WordWrap
        }
        Label {
            width: parent.width
            visible: text.length > 0
            text: panel.body
            size: Theme.typeSecondary
            color: Theme.textCardBody
            lineHeightMode: Text.FixedHeight
            lineHeight: Theme.fs(19)
            wrapMode: Text.WordWrap
        }
        Item { width: 1; height: Theme.u(6); visible: panel.action.length > 0 }
        Button {
            visible: panel.action.length > 0
            text: panel.action
            style: "secondary"
            size: "small"
            busy: panel.busy
            onClicked: panel.triggered()
        }
    }
}
