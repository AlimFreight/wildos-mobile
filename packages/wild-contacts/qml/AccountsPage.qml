import QtQuick
import Wild.Ui
import WildContacts.Backend

// Sync with your own CardDAV and CalDAV servers. Optional: contacts and
// calendars work on the phone alone, and nothing is ever sent to Wild OS.
Page {
    id: page
    property var app
    property var accounts: []
    property string removing: ""
    property string removingTitle: ""
    title: qsTr("Accounts and sync")
    headerStyle: "title"
    refreshable: accounts.length > 0
    onRefresh: { refreshing = true; Pim.syncNow(""); done.start() }
    Timer { id: done; interval: 1500; onTriggered: page.refreshing = false }

    function reload() { accounts = Pim.accounts() }
    Connections { target: Pim; function onChanged() { page.reload() } }
    Component.onCompleted: reload()
    // The state line ("Synced 2 minutes ago") moves on by itself.
    Timer { interval: 30000; running: page.accounts.length > 0; repeat: true; onTriggered: page.reload() }

    function stateText(a) {
        if (a.state === "syncing") return qsTr("Syncing")
        if (a.state === "locked") return qsTr("Waiting for the keyring. Unlock the phone.")
        if (a.state === "auth") return qsTr("The server no longer accepts the password")
        if (a.state === "error") return a.message || qsTr("The last sync failed")
        if (!a.lastSync) return qsTr("Not synced yet")
        const mins = Math.round((Date.now() - a.lastSync) / 60000)
        return mins < 1 ? qsTr("Synced just now") : mins === 1 ? qsTr("Synced a minute ago")
             : mins < 60 ? qsTr("Synced %1 minutes ago").arg(mins)
             : qsTr("Synced at %1").arg(Qt.locale().toString(new Date(a.lastSync), "HH:mm"))
    }

    Gap { size: 12 }
    Banner {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        tone: "info"
        title: qsTr("Your own server, or none")
        body: qsTr("Contacts and calendars live on this phone. Add a CardDAV or CalDAV server you trust, such as Nextcloud, Radicale or Fastmail, to keep them in step with your other devices. Wild OS never sees them.")
    }
    Gap { size: 18 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        Repeater {
            model: page.accounts
            ListRow {
                required property var modelData
                icon: "globe"
                iconStyle: "plain"
                titleWeight: 400
                minHeight: 66
                title: modelData.title
                subtitle: page.stateText(modelData) + "\n"
                          + qsTr("%1 address books, %2 calendars").arg(modelData.books).arg(modelData.calendars)
                chevron: false
                onClicked: { page.removing = modelData.id; page.removingTitle = modelData.title }
                IconButton {
                    path: "M21 12a9 9 0 0 1-15.5 6.2M3 12a9 9 0 0 1 15.5-6.2M18.5 2v4h-4M5.5 22v-4h4"
                    iconSize: 20
                    label: qsTr("Sync now")
                    onClicked: Pim.syncNow(modelData.id)
                }
            }
        }
        ListRow {
            objectName: "accounts-add"
            icon: "plus"
            iconStyle: "plain"
            iconColor: Theme.accent
            titleColor: Theme.accent
            titleWeight: 500
            title: qsTr("Add an account")
            chevron: false
            onClicked: page.app.addAccount()
        }
    }

    overlay: ConfirmSheet {
        open: page.removing.length > 0
        title: qsTr("Remove %1?").arg(page.removingTitle)
        body: qsTr("Its contacts and calendars leave this phone. They stay on the server.")
        confirmText: qsTr("Remove account")
        onConfirmed: { Pim.removeAccount(page.removing); page.removing = "" }
        onCancelled: page.removing = ""
    }
}
