import QtQuick

// A text field: 56 high, radius 14, #1d1f21 with a #252729 border, an
// optional leading icon, a placeholder, and Wild OS touch selection (long
// press, double-tap, handles, magnifier, Cut / Copy / Paste / Select all).
Rectangle {
    id: field
    property alias text: input.text
    property string placeholder
    property string icon
    property alias echoMode: input.echoMode
    property alias inputMethodHints: input.inputMethodHints
    property alias input: input
    signal accepted()

    implicitHeight: Theme.u(56)
    height: implicitHeight
    radius: Theme.u(Theme.radiusControl)
    color: Theme.surface2
    border.color: input.activeFocus ? Theme.border : Theme.borderSubtle
    border.width: 1

    // The whole field takes the tap, not only the line of text inside it: a
    // tap above or below the text did nothing, so the keyboard seemed not
    // to open on the first go.
    TapHandler {
        onTapped: {
            input.forceActiveFocus()
            Qt.inputMethod.show()
        }
    }

    Icon {
        id: lead
        visible: field.icon.length > 0
        x: Theme.u(20)
        anchors.verticalCenter: parent.verticalCenter
        name: field.icon
        size: 22
    }

    TextInput {
        id: input
        anchors.left: lead.visible ? lead.right : parent.left
        anchors.leftMargin: Theme.u(lead.visible ? 12 : 20)
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(20)
        anchors.verticalCenter: parent.verticalCenter
        color: Theme.textPrimary
        font.family: Theme.fontUi
        font.pixelSize: Theme.fs(17)
        font.weight: Theme.weight(400)
        selectionColor: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.45)
        selectedTextColor: Theme.textPrimary
        clip: true
        passwordMaskDelay: Theme.showPasswords ? 1500 : 0
        onAccepted: field.accepted()
        Accessible.role: Accessible.EditableText
        Accessible.name: field.placeholder

        Label {
            anchors.verticalCenter: parent.verticalCenter
            visible: input.text.length === 0 && input.preeditText.length === 0
            text: field.placeholder
            size: 17
            opacity: 0.5
        }
        TextSelection { input: input }
    }
}
