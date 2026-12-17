import QtQuick
import Wild.Ui

// Asks for the password of a backup being imported.
Item {
    id: root
    property bool open: false
    property string fileName
    property bool wrong: false
    property bool busy: false
    signal submitted(string password)
    signal cancelled()

    anchors.fill: parent
    visible: open || scrim.opacity > 0
    onOpenChanged: {
        if (open) {
            field.text = ""
            field.input.forceActiveFocus()
        } else {
            field.input.focus = false
            Qt.inputMethod.hide()
        }
    }

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "black"
        opacity: root.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; enabled: root.open; onClicked: root.cancelled() }
    }

    Sheet {
        open: root.open
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(330)
        onClosed: root.cancelled()

        Label {
            width: parent.width
            text: qsTr("Enter the backup's password")
            size: 20
            weight: 600
        }
        Label {
            width: parent.width
            text: root.wrong ? qsTr("That password did not open %1. Try again.").arg(root.fileName)
                             : qsTr("%1 is encrypted with the password you chose in the app that made it.").arg(root.fileName)
            color: root.wrong ? Theme.textDestructive : Theme.textSecondary
            size: 15
            wrapMode: Text.WordWrap
        }
        TextField {
            id: field
            width: parent.width
            placeholder: qsTr("Password")
            icon: "key"
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            onAccepted: root.submitted(text)
        }
        Button {
            width: parent.width
            text: qsTr("Import")
            busy: root.busy
            onClicked: root.submitted(field.text)
        }
    }
}
