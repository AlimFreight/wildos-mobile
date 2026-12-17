import QtQuick
import Wild.Ui

// Copy and Paste over a selection in the terminal, drawn as Wild.Ui's
// text toolbar is.
Rectangle {
    id: bar
    property bool canCopy: true
    signal copy()
    signal paste()

    height: Theme.u(44)
    width: actions.width
    radius: Theme.u(Theme.radiusControl)
    color: Theme.surface2
    border.color: Theme.border
    border.width: 1

    component Action: Item {
        id: action
        property string text
        signal triggered()
        width: label.implicitWidth + Theme.u(28)
        height: Theme.u(44)
        Label { id: label; anchors.centerIn: parent; text: action.text; size: 15; weight: 600 }
        Pressable { anchors.fill: parent; onClicked: action.triggered() }
    }

    Row {
        id: actions
        Action { visible: bar.canCopy; text: qsTr("Copy"); onTriggered: bar.copy() }
        Action { text: qsTr("Paste"); onTriggered: bar.paste() }
    }
}
