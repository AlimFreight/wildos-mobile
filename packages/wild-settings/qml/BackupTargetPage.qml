import QtQuick
import Wild.Ui
import WildSettings.Backend

// Where backups go: a USB drive plugged into the phone, your own computer
// over SFTP, or a WebDAV folder (a NAS, Nextcloud you run). Each is a
// place the person owns; Wild OS runs no backup service.
Page {
    id: page
    title: qsTr("Back up to")

    property var drives: []
    property string sshPublic: ""
    property bool copied: false

    function findDrives() {
        Sys.start("lsblk", ["-J", "-b", "-o", "PATH,UUID,LABEL,FSTYPE,SIZE,RM,HOTPLUG,TRAN,MOUNTPOINT"], r => {
            const out = []
            try {
                const walk = (list, removable) => {
                    for (const d of list || []) {
                        const rm = removable || d.rm === true || d.rm === "1" || d.hotplug === true || d.hotplug === "1" || d.tran === "usb"
                        if (rm && d.uuid && d.fstype && d.fstype !== "crypto_LUKS" && d.fstype !== "swap")
                            out.push({ path: d.path, uuid: d.uuid, label: d.label || qsTr("USB drive"), size: Number(d.size) })
                        walk(d.children, rm)
                    }
                }
                walk(JSON.parse(r.out).blockdevices, false)
            } catch (e) {}
            page.drives = out
        })
    }
    Component.onCompleted: {
        findDrives()
        if (Backup.kind === "sftp") Backup.ensureSshKey(k => page.sshPublic = k)
    }
    refreshable: true
    onRefresh: { findDrives(); refreshing = false }

    readonly property IniFile conf: Backup.conf
    function choose(kind) {
        conf.setValue("target/kind", kind)
        Backup.snapshots = []
        Backup.mountPoint = ""
        Backup.error = ""
    }
    function edit(key, title, placeholder, hints, secret) {
        const p = pageStack.push(Qt.resolvedUrl("TextEntryPage.qml"), {
            title: title, text: secret ? "" : String(conf.value(key, "")), placeholder: placeholder,
            hints: hints || (Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText), secret: !!secret })
        return p
    }

    Heading { text: qsTr("A drive") }

    Group {
        Repeater {
            model: page.drives
            delegate: CheckRow {
                required property var modelData
                glyph: "drive"
                title: modelData.label
                subtitle: Sys.size(modelData.size)
                selected: Backup.kind === "drive" && String(page.conf.value("drive/uuid", "")) === modelData.uuid
                onClicked: {
                    page.conf.setValue("drive/uuid", modelData.uuid)
                    page.conf.setValue("drive/label", modelData.label)
                    page.choose("drive")
                }
            }
        }
        GlyphRow {
            visible: page.drives.length === 0
            glyph: "drive"
            title: qsTr("No drive plugged in")
            subtitle: qsTr("Plug a USB drive into the phone, then pull down to look again")
            chevron: false
            interactive: false
        }
    }

    Heading { text: qsTr("Your computer, over SFTP") }

    Group {
        CheckRow {
            objectName: "target-sftp"
            glyph: "server"
            title: qsTr("Use a computer")
            subtitle: qsTr("Any computer or server you can reach with SSH")
            selected: Backup.kind === "sftp"
            onClicked: {
                page.choose("sftp")
                Backup.ensureSshKey(k => page.sshPublic = k)
            }
        }
        GlyphRow {
            visible: Backup.kind === "sftp"
            glyph: "server"
            title: qsTr("Computer")
            subtitle: String(page.conf.value("sftp/host", "")) || qsTr("Name or address")
            onClicked: page.edit("sftp/host", qsTr("Computer"), qsTr("For example, 192.168.1.20")).saved.connect(v => page.conf.setValue("sftp/host", v))
        }
        GlyphRow {
            visible: Backup.kind === "sftp"
            icon: "person"
            title: qsTr("User name")
            subtitle: String(page.conf.value("sftp/user", "")) || qsTr("Your user on that computer")
            onClicked: page.edit("sftp/user", qsTr("User name"), "").saved.connect(v => page.conf.setValue("sftp/user", v))
        }
        GlyphRow {
            visible: Backup.kind === "sftp"
            icon: "folder"
            title: qsTr("Folder")
            subtitle: String(page.conf.value("sftp/path", "WildOS-backup"))
            onClicked: page.edit("sftp/path", qsTr("Folder"), "WildOS-backup").saved.connect(v => page.conf.setValue("sftp/path", v || "WildOS-backup"))
        }
        GlyphRow {
            visible: Backup.kind === "sftp" && page.sshPublic.length > 0
            glyph: "copy"
            title: page.copied ? qsTr("Key copied") : qsTr("Copy the phone's key")
            subtitle: qsTr("Add it to ~/.ssh/authorized_keys on the computer")
            chevron: false
            onClicked: {
                clip.text = page.sshPublic
                clip.selectAll()
                clip.copy()
                page.copied = true
            }
        }
    }

    SelectableText {
        visible: Backup.kind === "sftp" && page.sshPublic.length > 0
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(10)
        text: page.sshPublic
        size: 13
        color: Theme.textSecondary
        wrapMode: Text.WrapAnywhere
    }
    TextEdit { id: clip; visible: false }

    Heading { text: qsTr("A WebDAV folder") }

    Group {
        CheckRow {
            objectName: "target-webdav"
            glyph: "browser"
            title: qsTr("Use WebDAV")
            subtitle: Backup.hasRclone ? qsTr("Your NAS or a Nextcloud you run") : qsTr("Needs rclone, which is not installed")
            enabled: Backup.hasRclone
            selected: Backup.kind === "webdav"
            onClicked: page.choose("webdav")
        }
        GlyphRow {
            visible: Backup.kind === "webdav"
            glyph: "link"
            icon: "link"
            title: qsTr("Address")
            subtitle: String(page.conf.value("webdav/url", "")) || qsTr("https://")
            onClicked: page.edit("webdav/url", qsTr("Address"), "https://", Qt.ImhUrlCharactersOnly).saved.connect(v => page.conf.setValue("webdav/url", v))
        }
        GlyphRow {
            visible: Backup.kind === "webdav"
            icon: "person"
            title: qsTr("User name")
            subtitle: String(page.conf.value("webdav/user", "")) || qsTr("Not set")
            onClicked: page.edit("webdav/user", qsTr("User name"), "").saved.connect(v => page.conf.setValue("webdav/user", v))
        }
        GlyphRow {
            visible: Backup.kind === "webdav"
            icon: "key"
            title: qsTr("Password")
            subtitle: String(page.conf.value("webdav/obscured", "")).length > 0 ? qsTr("Saved") : qsTr("Not set")
            onClicked: page.edit("webdav/obscured", qsTr("WebDAV password"), "", Qt.ImhSensitiveData | Qt.ImhNoPredictiveText, true).saved.connect(v => {
                // rclone takes the password only in its obscured form.
                Sys.start("rclone", ["obscure", "-"], r => { if (r.code === 0) page.conf.setValue("webdav/obscured", r.out.trim()) }, {}, v)
                Secrets.store(qsTr("Backup WebDAV password"), Backup.webdavKey, v)
            })
        }
    }

    Note { text: qsTr("Backups are encrypted on the phone before they leave it, so the drive, computer or server only ever holds scrambled data.") }
}
