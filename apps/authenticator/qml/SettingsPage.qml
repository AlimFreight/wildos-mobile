import QtQuick
import Wild.Ui

// Security and backups, in the Privacy board's grouped rows.
Page {
    id: page
    title: qsTr("Settings")
    property string note: ""

    Connections {
        target: auth
        function onExported(path) { page.note = qsTr("Saved to Documents as %1. It opens with your vault password, here or in Aegis.").arg(path.split("/").pop()) }
        function onPasswordChanged() { page.note = qsTr("Password changed.") }
    }

    readonly property var lockChoices: [[0, qsTr("Right away")], [60, qsTr("After 1 minute")], [300, qsTr("After 5 minutes")], [1800, qsTr("After 30 minutes")]]
    function lockLabel(s) {
        for (const c of lockChoices) if (c[0] === s) return c[1]
        return qsTr("After %n seconds", "", s)
    }

    Gap { size: 16 }

    Banner {
        visible: page.note.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        tone: "protected"
        title: page.note
    }

    Gap { size: page.note.length > 0 ? 12 : 0 }

    SectionHeader {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        text: qsTr("Locking")
    }
    Gap { size: 10 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        ListRow {
            icon: "lock"
            minHeight: 66
            title: qsTr("Lock when you leave the app")
            subtitle: page.lockLabel(auth.lockAfter)
            onClicked: {
                const i = page.lockChoices.findIndex(c => c[0] === auth.lockAfter)
                auth.lockAfter = page.lockChoices[(i + 1) % page.lockChoices.length][0]
            }
        }
        ListRow {
            icon: "key"
            minHeight: 66
            title: qsTr("Unlock with phone PIN")
            subtitle: auth.pinUnlockSupported ? qsTr("Your password still works")
                                              : qsTr("Needs a newer Wild OS")
            chevron: false
            interactive: auth.pinUnlockSupported
            Switch {
                visible: auth.pinUnlockSupported
                checked: auth.pinUnlockOn
                busy: auth.busy
                onToggled: (on) => auth.setPinUnlock(on)
            }
        }
        ListRow {
            icon: "shield"
            minHeight: 66
            title: qsTr("Change password")
            onClicked: page.pageStack.push(Qt.resolvedUrl("PasswordPage.qml"))
        }
        ListRow {
            icon: "lock"
            minHeight: 56
            title: qsTr("Lock now")
            chevron: false
            onClicked: auth.lock()
        }
    }

    Gap { size: 20 }

    SectionHeader {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        text: qsTr("Backups")
    }
    Gap { size: 10 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        ListRow {
            icon: "folder"
            minHeight: 66
            title: qsTr("Back up after every change")
            subtitle: auth.lastBackup.length > 0 ? qsTr("Last %1, in Documents").arg(auth.lastBackup) : qsTr("Encrypted, to Documents")
            chevron: false
            Switch {
                checked: auth.backupsOn
                onToggled: (on) => auth.backupsOn = on
            }
        }
        ListRow {
            icon: "download"
            minHeight: 66
            title: qsTr("Export your codes")
            subtitle: qsTr("An encrypted file Aegis can open too")
            onClicked: auth.exportVault()
        }
        ListRow {
            icon: "plus"
            minHeight: 66
            title: qsTr("Bring codes from another app")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ImportPage.qml"))
        }
    }

    Gap { size: 20 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: qsTr("Authenticator has no internet access. Your codes stay in an encrypted vault on this phone, in the open format of Aegis Authenticator. It builds on Aegis by Beem Development and Keysmith by KDE, under the GNU GPL version 3 or later.")
        size: 13
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
}
