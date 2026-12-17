import QtQuick
import Wild.Ui
import WildSettings.Backend

// One saved password: where it is for, the user name, the password after
// the PIN, copy and delete. For a Wi-Fi network, deleting forgets it.
Page {
    id: page
    property var entry: ({})
    title: entry.place || ""

    property string secret: ""
    property bool askPin: false
    property bool confirmDelete: false
    property bool copied: false

    function show() {
        if (!Secrets.unlocked) {
            askPin = true
            return
        }
        secret = Secrets.reveal(entry.path)
    }
    Connections {
        target: Secrets
        function onUnlockedChanged() { if (!Secrets.unlocked) page.secret = "" }
    }
    Component.onDestruction: secret = ""

    TextEdit { id: clip; visible: false }

    Gap { size: 16 }

    Group {
        GlyphRow {
            visible: (page.entry.user || "").length > 0
            icon: "person"
            title: qsTr("User name")
            subtitle: page.entry.user || ""
            chevron: false
            interactive: false
        }
        GlyphRow {
            objectName: "password-row"
            icon: "key"
            title: qsTr("Password")
            subtitle: page.secret.length > 0 ? page.secret : "••••••••"
            chevron: false
            onClicked: page.secret.length > 0 ? page.secret = "" : page.show()
            Label {
                text: page.secret.length > 0 ? qsTr("Hide") : qsTr("Show")
                size: 15
                weight: 600
                color: Theme.accent
            }
        }
    }

    Gap { size: 16 }

    Row {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(16)
        spacing: Theme.u(8)
        readonly property real tileWidth: (page.width - Theme.u(32) - spacing) / 2
        ActionTile {
            width: parent.tileWidth
            text: page.copied ? qsTr("Copied") : qsTr("Copy")
            icon: "check"
            onClicked: {
                if (page.secret.length === 0) {
                    page.show()
                    return
                }
                clip.text = page.secret
                clip.selectAll()
                clip.copy()
                clip.text = ""
                page.copied = true
            }
        }
        ActionTile {
            width: parent.tileWidth
            text: page.entry.wifi ? qsTr("Forget network") : qsTr("Delete")
            icon: "trash"
            destructive: true
            onClicked: page.confirmDelete = true
        }
    }

    Note {
        gap: 16
        text: page.entry.wifi ? qsTr("Share this network by showing the password to someone you trust.")
                              : qsTr("Saved %1").arg(page.entry.created ? Qt.formatDate(page.entry.created, Qt.DefaultLocaleLongDate) : "")
    }

    overlay: [
        PinSheet {
            open: page.askPin
            onClosed: page.askPin = false
            onUnlocked: {
                page.askPin = false
                page.secret = Secrets.reveal(page.entry.path)
            }
        },
        ConfirmSheet {
            open: page.confirmDelete
            title: page.entry.wifi ? qsTr("Forget %1?").arg(page.entry.place) : qsTr("Delete this password?")
            body: page.entry.wifi ? qsTr("The phone stops joining this network until you enter the password again.")
                                  : qsTr("Apps that used it will ask you to sign in again.")
            confirmText: page.entry.wifi ? qsTr("Forget") : qsTr("Delete")
            onConfirmed: {
                page.confirmDelete = false
                Secrets.remove(page.entry.path)
                page.back()
            }
            onCancelled: page.confirmDelete = false
        }
    ]
}
