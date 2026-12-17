import QtQuick
import Wild.Ui
import WildContacts.Backend

// A CardDAV and CalDAV server: its address, your user name and a password
// (an app password where the server offers them). The password goes into
// the phone's keyring, which only opens with your PIN.
Page {
    id: page
    property var app
    property bool busy: false
    property string error
    title: qsTr("Add an account")
    headerStyle: "title"

    readonly property bool ready: server.text.trim().length > 3 && user.text.trim().length > 0 && password.text.length > 0

    Connections {
        target: Pim
        function onAccountAdded(id) {
            page.busy = false
            page.app.toast(qsTr("Account added. Syncing."))
            page.pageStack.pop()
        }
        function onAccountFailed(message) {
            page.busy = false
            page.error = message
        }
    }

    Gap { size: 16 }
    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        spacing: Theme.u(10)
        TextField {
            id: server
            objectName: "account-server"
            width: parent.width
            icon: "globe"
            placeholder: qsTr("Server address")
            inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
        }
        TextField {
            id: user
            objectName: "account-user"
            width: parent.width
            icon: "person"
            placeholder: qsTr("User name")
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        }
        TextField {
            id: password
            objectName: "account-password"
            width: parent.width
            icon: "key"
            placeholder: qsTr("Password or app password")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
        }
        Label {
            visible: page.error.length > 0
            width: parent.width
            wrapMode: Text.WordWrap
            text: page.error
            size: 15
            color: Theme.textDestructive
        }
        Item { width: 1; height: Theme.u(6) }
        Button {
            objectName: "account-add"
            width: parent.width
            text: page.busy ? qsTr("Looking for your contacts and calendars") : qsTr("Add account")
            busy: page.busy
            enabled: page.ready && !page.busy
            onClicked: {
                page.error = ""
                page.busy = true
                Pim.addAccount(server.text.trim(), user.text.trim(), password.text)
            }
        }
        Item { width: 1; height: Theme.u(10) }
        SectionHeader { text: qsTr("Where to find the address") }
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: qsTr("Nextcloud: your Nextcloud address, for example https://cloud.example.org\n"
                       + "Fastmail: https://carddav.fastmail.com for contacts, https://caldav.fastmail.com for calendars, with an app password\n"
                       + "Radicale and Baïkal: the address you reach them at, for example http://192.168.1.10:5232\n"
                       + "iCloud: https://contacts.icloud.com and https://caldav.icloud.com, with an app-specific password")
            size: 14
            lineHeight: 1.35
            color: Theme.textSecondary
        }
    }
}
