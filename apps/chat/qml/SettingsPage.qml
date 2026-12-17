import QtQuick
import Wild.Ui
import WildChat.Backend

// The account, what the app keeps private, and about. Built from the
// Settings board's grouped list.
Page {
    id: page
    property var app
    title: qsTr("Settings")
    headerStyle: "title"
    showBack: true

    overlay: ConfirmSheet {
        id: logout
        title: qsTr("Sign out of Telegram?")
        body: qsTr("Chats stay on Telegram and come back when you sign in again. Secret chats end: they live only on this phone.")
        confirmText: qsTr("Sign out")
        cancelText: qsTr("Stay signed in")
        onConfirmed: { open = false; Telegram.logOut() }
        onCancelled: open = false
    }

    SectionHeader { text: qsTr("Account"); anchors.left: parent.left; anchors.leftMargin: Theme.u(22) }
    Gap { size: 8 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        ListRow {
            title: Telegram.myName.length > 0 ? Telegram.myName : qsTr("Signed in")
            subtitle: Telegram.myPhone
            icon: "person"
            iconStyle: "circle"
            interactive: false
        }
        ListRow {
            title: qsTr("Connection")
            value: App.demo ? qsTr("Demo, offline")
                 : Telegram.connection === "ready" ? (Telegram.testDc ? qsTr("Test servers") : qsTr("Connected"))
                 : Telegram.connection === "waiting-network" ? qsTr("No network") : qsTr("Connecting")
            icon: "network"
            iconStyle: "circle"
            interactive: false
        }
    }

    Gap { size: 22 }
    SectionHeader { text: qsTr("Privacy"); anchors.left: parent.left; anchors.leftMargin: Theme.u(22) }
    Gap { size: 8 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        ListRow {
            title: qsTr("Contacts")
            subtitle: qsTr("Never uploaded. Wild OS does not give apps your address book, and %1 does not ask for it.").arg(App.name)
            icon: "person"
            iconStyle: "circle"
            interactive: false
        }
        ListRow {
            title: qsTr("Secret chats")
            subtitle: qsTr("Encrypted end to end and kept on this phone. Start one from a person's chat menu.")
            icon: "lock"
            iconStyle: "circle"
            interactive: false
        }
        ListRow {
            title: qsTr("Cloud chats")
            subtitle: qsTr("Other chats are stored by Telegram, encrypted between this phone and Telegram's servers.")
            icon: "shield"
            iconStyle: "circle"
            interactive: false
        }
    }

    Gap { size: 22 }
    SectionHeader { text: qsTr("About"); anchors.left: parent.left; anchors.leftMargin: Theme.u(22) }
    Gap { size: 8 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        ListRow { title: App.name; value: App.version; iconStyle: "none"; interactive: false }
        ListRow {
            title: qsTr("Unofficial app")
            subtitle: qsTr("Uses the Telegram API through TDLib 1.8.70. Not made by Telegram. No ads of its own; channels show Telegram's sponsored messages.")
            iconStyle: "none"
            interactive: false
        }
        ListRow {
            title: qsTr("Calls")
            subtitle: qsTr("Not in this version")
            iconStyle: "none"
            interactive: false
        }
    }

    Gap { size: 22 }
    Button {
        visible: !App.demo
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        text: qsTr("Sign out")
        style: "destructive"
        size: "medium"
        onClicked: logout.open = true
    }
    Gap { size: 40 }
}
