import QtQuick
import Wild.Ui

// Edit one value: a field and Save. saved(text) is emitted and the page
// goes back. secret hides what is typed.
Page {
    id: page
    property string text
    property string placeholder
    property string note
    property bool secret: false
    property bool multiline: false
    property int hints: Qt.ImhNone
    property string saveText: qsTr("Save")
    property bool allowEmpty: true
    signal saved(string text)

    Gap { size: 16 }

    TextField {
        id: field
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        text: page.text
        placeholder: page.placeholder
        echoMode: page.secret ? TextInput.Password : TextInput.Normal
        inputMethodHints: page.hints
        onAccepted: save.clicked()
        Component.onCompleted: input.forceActiveFocus()
    }

    Note { visible: page.note.length > 0; text: page.note }

    Gap { size: 20 }

    Button {
        id: save
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        text: page.saveText
        enabled: page.allowEmpty || field.text.trim().length > 0
        onClicked: {
            page.saved(field.text.trim())
            page.back()
        }
    }
}
