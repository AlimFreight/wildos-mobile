import QtQuick

// The search field from the Settings board: 52 points, 14 corners, #1a1d23
// with no border, a 22 point magnifier and a 17 point placeholder.
Rectangle {
    id: field
    property alias text: input.text
    property string placeholder
    property alias input: input
    signal accepted()

    implicitHeight: Theme.u(52)
    height: implicitHeight
    radius: Theme.u(14)
    color: Theme.card

    Icon {
        id: glass
        x: Theme.u(20)
        anchors.verticalCenter: parent.verticalCenter
        name: "search"
        size: 22
        strokeWidth: 1.8
        color: Theme.textSecondary
    }

    TextInput {
        id: input
        anchors.left: glass.right
        anchors.leftMargin: Theme.u(14)
        anchors.right: clear.left
        anchors.rightMargin: Theme.u(8)
        anchors.verticalCenter: parent.verticalCenter
        color: Theme.textPrimary
        font.family: Theme.fontUi
        font.pixelSize: Theme.fs(17)
        font.weight: Theme.weight(400)
        selectionColor: Theme.selection
        clip: true
        inputMethodHints: Qt.ImhNoPredictiveText
        // Return searches and puts the keyboard away, as Android's search
        // action does: it stayed over the results in Maps and Reel, and
        // only a back swipe or the screen locking took it down.
        onAccepted: {
            field.accepted()
            input.focus = false
            Qt.inputMethod.hide()
        }
        TextSelection { input: input }
        Accessible.role: Accessible.EditableText
        Accessible.name: field.placeholder

        Label {
            anchors.verticalCenter: parent.verticalCenter
            visible: input.text.length === 0
            text: field.placeholder
            size: 17
            color: Theme.textSecondary
        }
    }

    Item {
        id: clear
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(8)
        anchors.verticalCenter: parent.verticalCenter
        width: input.text.length > 0 ? Theme.u(44) : 0
        height: Theme.u(44)
        visible: width > 0
        Icon {
            anchors.centerIn: parent
            name: "close"
            size: 18
            opacity: 0.7
        }
        MouseArea {
            anchors.fill: parent
            onClicked: input.text = ""
        }
    }

    // Below the text: a tap on the icon or padding focuses the field; taps on
    // the text go to its touch selection.
    MouseArea {
        z: -1
        anchors.fill: parent
        anchors.rightMargin: clear.width
        onClicked: input.forceActiveFocus()
        cursorShape: Qt.IBeamCursor
    }
}
