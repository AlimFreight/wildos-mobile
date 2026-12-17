import QtQuick
import Wild.Ui

// One account: rename it, see how its codes are made, or remove it.
Page {
    id: page
    property string uuid
    readonly property var info: auth.details(uuid)
    property bool confirming: false
    title: info.issuer && info.issuer.length > 0 ? info.issuer : qsTr("Account")

    Gap { size: 16 }

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        spacing: Theme.u(10)
        TextField {
            id: issuer
            width: parent.width
            placeholder: qsTr("Service")
            text: page.info.issuer || ""
        }
        TextField {
            id: name
            width: parent.width
            placeholder: qsTr("Account")
            text: page.info.name || ""
            inputMethodHints: Qt.ImhNoAutoUppercase
        }
        Button {
            width: parent.width
            size: "medium"
            text: qsTr("Save")
            enabled: issuer.text !== (page.info.issuer || "") || name.text !== (page.info.name || "")
            opacity: enabled ? 1 : 0.5
            onClicked: {
                auth.edit(page.uuid, issuer.text, name.text)
                page.pageStack.pop()
            }
        }
    }

    Gap { size: 20 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        component Fact: ListRow {
            iconStyle: "none"
            titleWeight: 400
            chevron: false
            interactive: false
        }
        Fact {
            title: qsTr("Kind")
            value: page.info.type === "hotp" ? qsTr("Counter based") : page.info.type === "steam" ? qsTr("Steam Guard") : qsTr("Time based")
        }
        Fact {
            visible: page.info.type === "totp"
            title: qsTr("New code every")
            value: qsTr("%n seconds", "", page.info.period || 30)
        }
        Fact {
            visible: page.info.type === "hotp"
            title: qsTr("Counter")
            value: String(page.info.counter)
        }
        Fact {
            title: qsTr("Length")
            value: qsTr("%n characters", "", page.info.digits || 6)
        }
        Fact {
            title: qsTr("Algorithm")
            value: (page.info.algorithm || "SHA1").replace("SHA", "SHA-")
        }
    }

    Gap { size: 20 }

    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        style: "destructive"
        text: qsTr("Remove account")
        onClicked: page.confirming = true
    }

    overlay: ConfirmSheet {
        open: page.confirming
        title: qsTr("Remove %1?").arg(page.title)
        body: qsTr("Before you remove it, turn off two-step sign-in on the site or move it to another app. Without this code you may not be able to sign in.")
        confirmText: qsTr("Remove")
        onConfirmed: {
            page.confirming = false
            auth.remove(page.uuid)
            page.pageStack.pop()
        }
        onCancelled: page.confirming = false
    }
}
