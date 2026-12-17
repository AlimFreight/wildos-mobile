import QtQuick
import Wild.Ui

Page {
    id: page
    title: qsTr("Change password")
    property string problem: ""

    Connections {
        target: auth
        function onPasswordChanged() { page.pageStack.pop() }
    }

    Gap { size: 16 }

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        spacing: Theme.u(10)
        TextField {
            id: current
            width: parent.width
            placeholder: qsTr("Current password")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        }
        TextField {
            id: next
            width: parent.width
            placeholder: qsTr("New password")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        }
        TextField {
            id: again
            width: parent.width
            placeholder: qsTr("New password again")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        }
        Label {
            width: parent.width
            text: page.problem.length > 0 ? page.problem : auth.error
            visible: text.length > 0
            size: 14
            color: Theme.textDestructive
            wrapMode: Text.WordWrap
        }
        Button {
            width: parent.width
            text: qsTr("Change password")
            busy: auth.busy
            onClicked: {
                if (next.text !== again.text) {
                    page.problem = qsTr("The two new passwords are not the same.")
                    return
                }
                page.problem = ""
                auth.changePassword(current.text, next.text)
            }
        }
        Label {
            width: parent.width
            text: qsTr("Backups and exports made before keep the password they were made with.")
            size: 13
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
        }
    }
}
