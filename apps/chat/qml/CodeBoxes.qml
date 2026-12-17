import QtQuick
import Wild.Ui

// The sign-in code as a row of boxes, one per digit, over a single hidden
// field so the keyboard, paste and backspace work as in any field.
Item {
    id: boxes
    property int length: 5
    property alias text: input.text
    signal complete()

    height: Theme.u(60)

    TextInput {
        id: input
        anchors.fill: parent
        opacity: 0
        maximumLength: boxes.length
        inputMethodHints: Qt.ImhDigitsOnly
        validator: RegularExpressionValidator { regularExpression: /[0-9]*/ }
        onTextChanged: if (text.length === boxes.length) boxes.complete()
        Component.onCompleted: if (boxes.visible) forceActiveFocus()
    }
    onVisibleChanged: if (visible) input.forceActiveFocus()

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: Theme.u(10)
        Repeater {
            model: boxes.length
            Rectangle {
                required property int index
                width: Math.min(Theme.u(52), (boxes.width - (boxes.length - 1) * Theme.u(10)) / boxes.length)
                height: Theme.u(60)
                radius: Theme.u(Theme.radiusControl)
                color: Theme.surface1
                border.color: input.activeFocus && index === Math.min(input.text.length, boxes.length - 1) ? Theme.accent : Theme.border
                border.width: 1
                Label {
                    anchors.centerIn: parent
                    text: input.text.charAt(parent.index)
                    size: 28
                    weight: 600
                }
            }
        }
    }
    MouseArea { anchors.fill: parent; onClicked: input.forceActiveFocus() }
    Accessible.role: Accessible.EditableText
    Accessible.name: qsTr("Code")
}
