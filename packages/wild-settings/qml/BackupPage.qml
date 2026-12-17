import QtQuick
import Wild.Ui
import WildSettings.Backend

// Backup and transfer: an encrypted copy of your files and settings on
// something you own, and restoring from it (Backup.qml does the work).
Page {
    id: page
    title: qsTr("Backup and transfer")

    property var restoring: null
    // The backup password lives in the keyring, which the PIN opens.
    property var afterPin: null
    function withKeyring(fn) {
        if (Secrets.keyringReady) fn()
        else afterPin = fn
    }
    property bool restored: false

    Component.onCompleted: Backup.listSnapshots()
    refreshable: Backup.configured
    refreshing: Backup.busy === "list"
    onRefresh: Backup.listSnapshots()

    function when(t) { return new Date(t).toLocaleString(Qt.locale(), Locale.ShortFormat) }

    Gap { size: 16 }

    Banner {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        tone: Backup.configured ? "protected" : "info"
        title: !Backup.hasRestic ? qsTr("Backup is not installed")
             : Backup.busy === "backup" ? qsTr("Backing up")
             : Backup.busy === "restore" ? qsTr("Restoring")
             : Backup.configured ? Backup.lastText : qsTr("Not set up")
        body: !Backup.hasRestic ? qsTr("This phone is missing restic, which Wild OS uses for backups.")
            : Backup.configured ? qsTr("Encrypted with your backup password, on %1.").arg(Backup.targetName)
            : qsTr("Choose a drive or your own computer, and a password only you know.")
    }

    Gap { size: 16 }

    Button {
        objectName: "backup-now"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        text: Backup.busy === "backup" ? qsTr("Backing up") : qsTr("Back up now")
        busy: Backup.busy === "backup"
        enabled: Backup.configured && Backup.busy.length === 0 && Backup.hasRestic
        onClicked: page.withKeyring(() => Backup.backupNow())
    }

    Note {
        visible: Backup.error.length > 0
        text: Backup.error
        color: Theme.privacyOn
    }

    Heading { text: qsTr("Where and how") }

    Group {
        GlyphRow {
            objectName: "backup-where"
            glyph: Backup.kind === "drive" ? "drive" : "server"
            title: qsTr("Back up to")
            subtitle: Backup.kind.length > 0 ? Backup.targetName : qsTr("Choose a place")
            enabled: Backup.hasRestic
            onClicked: page.pageStack.push(Qt.resolvedUrl("BackupTargetPage.qml"))
        }
        GlyphRow {
            objectName: "backup-password"
            icon: "key"
            title: qsTr("Backup password")
            subtitle: Backup.hasPassword ? qsTr("Set. You need it to restore on another phone.") : qsTr("Not set")
            enabled: Backup.hasRestic
            onClicked: page.withKeyring(() => {
                const p = page.pageStack.push(Qt.resolvedUrl("TextEntryPage.qml"), {
                    title: qsTr("Backup password"), secret: true, allowEmpty: false,
                    note: qsTr("At least 8 characters. Write it down somewhere safe: without it, nobody can open your backups, not even Wild OS."),
                    hints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                })
                p.saved.connect((v) => { if (v.length >= 8) Backup.setPassword(v) })
            })
        }
    }

    Note { text: qsTr("Backed up: your photos, files, messages and settings. Not included: caches, the trash, and apps, which come back from the Store.") }

    Heading {
        visible: Backup.configured
        text: qsTr("Restore")
    }

    Group {
        visible: Backup.configured && Backup.snapshots.length > 0
        Repeater {
            model: Backup.snapshots
            delegate: GlyphRow {
                required property var modelData
                glyph: "restore"
                title: page.when(modelData.time)
                subtitle: modelData.size > 0 ? Sys.size(modelData.size) : modelData.id
                enabled: Backup.busy.length === 0
                onClicked: page.restoring = modelData
            }
        }
    }

    Note {
        visible: Backup.configured && Backup.snapshots.length === 0
        gap: 4
        text: Backup.busy === "list" ? qsTr("Looking for backups.") : qsTr("No backups there yet.")
    }
    Note {
        visible: page.restored
        text: qsTr("Restored. Restart the phone so every app sees its files again.")
    }

    overlay: [
        PinSheet {
            open: page.afterPin !== null
            reason: qsTr("Enter your PIN to use the backup password kept in the keyring.")
            onClosed: page.afterPin = null
            onUnlocked: {
                const fn = page.afterPin
                page.afterPin = null
                if (fn) fn()
            }
        },
        ConfirmSheet {
            open: page.restoring !== null
            title: qsTr("Restore this backup?")
            body: qsTr("Files from %1 go back where they were, replacing the versions on the phone now. Files made since then stay.")
                  .arg(page.restoring ? page.when(page.restoring.time) : "")
            confirmText: qsTr("Restore")
            busy: Backup.busy === "restore"
            onConfirmed: page.withKeyring(() => {
                const id = page.restoring.full
                Backup.restore(id, ok => {
                    page.restoring = null
                    page.restored = ok
                })
            })
            onCancelled: page.restoring = null
        }
    ]
}
