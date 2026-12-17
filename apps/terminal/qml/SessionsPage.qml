import QtQuick
import Wild.Ui
import Wild.Platform
import "format.js" as Format

// The Sessions board: what is open, new sessions, saved hosts and the
// phone's SSH keys. Long press a session, host or key to remove it.
Page {
    id: page
    title: qsTr("Sessions")
    headerStyle: "title"

    // Ticks the "open 2 h" and "5 min" along while the page is up.
    property real now: Date.now()
    Timer {
        interval: 30000
        running: page.visible
        repeat: true
        onTriggered: page.now = Date.now()
    }

    function markOf(s) {
        if (s.ended) return TermColours.soft(0.3)
        return s.kind === "ssh" ? TermColours.green : Theme.accent
    }
    function shellName() {
        const p = Prefs.shell.length > 0 ? Prefs.shell : app.defaultShell
        return p.split("/").pop()
    }
    function startPlace() {
        return Prefs.startIn === "~" ? qsTr("your home folder") : Prefs.startIn.replace("~/", "")
    }
    function opened(index) {
        if (index < 0) return
        page.pageStack.pop()
    }

    Gap { size: 8 }

    Banner {
        visible: !app.hasSsh
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        tone: "attention"
        title: qsTr("This phone has no ssh")
        body: qsTr("Connecting to hosts needs the phone's ssh, which this Wild OS does not have. Local shells work as usual.")
    }
    Gap { size: app.hasSsh ? 0 : 12 }

    ListGroup {
        visible: app.sessions.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        Repeater {
            model: app.sessions
            BoardRow {
                required property var modelData
                required property int index
                icon: modelData.kind === "ssh" ? "server" : "phone"
                title: modelData.name
                subtitle: {
                    const s = modelData
                    const t = page.now >= 0 ? Format.open(s.started) : ""
                    const state = s.ended ? qsTr("ended") : t
                    return s.kind === "ssh" ? s.target + " · " + state
                                            : qsTr("Local shell") + " · " + s.shellName + " · " + state
                }
                mark: page.markOf(modelData)
                onClicked: {
                    app.current = index
                    page.pageStack.pop()
                }
                onHeld: {
                    closeConfirm.index = index
                    closeConfirm.title = qsTr("Close %1?").arg(modelData.name)
                    closeConfirm.open = true
                }
            }
        }
    }

    SectionHead { text: qsTr("New session") }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        BoardRow {
            icon: "terminal"
            title: qsTr("Local shell")
            subtitle: qsTr("%1 in %2").arg(page.shellName()).arg(page.startPlace())
            onClicked: page.opened(app.newLocal(Prefs.shell, Prefs.startIn))
        }
        BoardRow {
            icon: "shield"
            title: qsTr("Root shell")
            subtitle: qsTr("Asks for your PIN or fingerprint")
            onClicked: {
                const i = app.newRoot()
                if (i >= 0) page.opened(i)
            }
        }
        BoardRow {
            icon: "server"
            title: qsTr("Connect to a host")
            subtitle: qsTr("user@host or an IP address")
            interactive: app.hasSsh
            opacity: app.hasSsh ? 1 : 0.5
            onClicked: connectForm.show()
        }
    }

    SectionHead { text: qsTr("Saved hosts") }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        Repeater {
            model: app.hosts
            BoardRow {
                required property var modelData
                required property int index
                icon: "server"
                title: modelData.name
                subtitle: modelData.spec
                mono: true
                trailing: page.now >= 0 ? Format.ago(modelData.last) : ""
                interactive: app.hasSsh
                onClicked: page.opened(app.connectHost(index, Prefs.agentForwarding))
                onHeld: {
                    hostConfirm.index = index
                    hostConfirm.title = qsTr("Remove %1?").arg(modelData.name)
                    hostConfirm.open = true
                }
            }
        }
        BoardRow {
            icon: "plus"
            title: qsTr("Add a host")
            minHeight: 54
            onClicked: hostForm.show()
        }
    }

    SectionHead { text: qsTr("Keys") }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        Repeater {
            model: app.keys
            BoardRow {
                required property var modelData
                icon: "key"
                title: modelData.name
                subtitle: modelData.type.length > 0 ? modelData.type + " · " + modelData.short : modelData.short
                mono: true
                onClicked: app.copyPublicKey(modelData.path)
                onHeld: {
                    keyConfirm.path = modelData.path
                    keyConfirm.title = qsTr("Delete %1?").arg(modelData.name)
                    keyConfirm.open = true
                }
            }
        }
        BoardRow {
            icon: "plus"
            title: app.keyBusy ? qsTr("Making a key") : qsTr("Generate or import a key")
            minHeight: 54
            interactive: !app.keyBusy
            onClicked: keyChoice.open = true
        }
    }
    Gap { size: 10 }
    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        anchors.rightMargin: Theme.u(Theme.sectionInset)
        visible: app.keys.length > 0
        text: qsTr("Tap a key to copy its public half, then add it to the server's authorized_keys.")
        size: 13
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    FilePicker {
        id: picker
        onPicked: (urls, names) => {
            if (urls.length > 0) app.importKey(urls[0], names.length > 0 ? names[0] : "")
            picker.release()
        }
        onFailed: (error) => {
            if (error !== "cancelled")
                app.say(error === "absent" ? qsTr("This phone has no file picker yet") : qsTr("Could not open the picker"))
        }
    }

    overlay: [
        ChoiceSheet {
            id: keyChoice
            title: qsTr("SSH key")
            options: [["new", qsTr("Make a new ed25519 key")], ["import", qsTr("Import a private key file")]]
            onPicked: (v) => {
                if (v === "new") app.generateKey()
                else picker.open({ mode: "open" })
            }
        },
        FormSheet {
            id: connectForm
            title: qsTr("Connect to a host")
            firstLabel: qsTr("user@host or an IP address")
            firstMono: true
            switchLabel: qsTr("Save this host")
            actionText: qsTr("Connect")
            onDone: {
                if (first.trim().length === 0) return
                let i = -1
                if (switchOn) {
                    if (app.addHost("", first)) i = app.connectHost(app.hosts.length - 1, Prefs.agentForwarding)
                } else {
                    i = app.connectTo(first, "", Prefs.agentForwarding)
                }
                if (i >= 0) {
                    open = false
                    page.pageStack.pop()
                }
            }
        },
        FormSheet {
            id: hostForm
            title: qsTr("Add a host")
            firstLabel: qsTr("Name, such as web-01")
            secondLabel: qsTr("user@host, and -p for another port")
            secondMono: true
            actionText: qsTr("Save host")
            onDone: {
                if (second.trim().length === 0) return
                if (app.addHost(first, second)) open = false
            }
        },
        ConfirmSheet {
            id: closeConfirm
            property int index: -1
            body: qsTr("Anything running in it stops.")
            confirmText: qsTr("Close session")
            onConfirmed: {
                app.closeSession(index)
                open = false
            }
        },
        ConfirmSheet {
            id: hostConfirm
            property int index: -1
            body: qsTr("It goes from your saved hosts. Its key stays in Known hosts.")
            confirmText: qsTr("Remove host")
            onConfirmed: {
                app.removeHost(index)
                open = false
            }
        },
        ConfirmSheet {
            id: keyConfirm
            property string path
            body: qsTr("Servers that only know this key will stop letting you in from this phone.")
            confirmText: qsTr("Delete key")
            onConfirmed: {
                app.removeKey(path)
                open = false
            }
        }
    ]
}
