import QtQuick
import Wild.Ui
import Wild.Platform
import WildChat.Backend

// The + button's sheet: Camera, Photos and videos, or Files. Photos and
// files come through the platform's picker, so the app sees only what the
// person picks (files at first use, platform level 2).
Item {
    id: attach
    property var app
    property bool open: false
    signal sendFiles(var paths, string caption)
    signal camera()

    function show() {
        Qt.inputMethod.hide()
        open = true
    }
    function close() { open = false }
    function pick(media) {
        close()
        picker.open(media ? { mode: "open-multiple", suffixes: ["jpg", "jpeg", "png", "webp", "heic", "mp4", "webm", "mkv", "mov"] }
                          : { mode: "open-multiple" })
    }

    FilePicker {
        id: picker
        onPicked: (urls, names) => {
            const paths = Gallery.importPicked(urls, names)
            picker.release()
            if (paths.length > 0) attach.sendFiles(paths, "")
            else attach.app.toast(qsTr("Could not read what you picked"))
        }
        onFailed: (error) => {
            if (error !== "cancelled") attach.app.toast(error === "absent" ? qsTr("This phone has no file picker yet") : qsTr("Could not open the picker"))
        }
    }

    visible: open || scrim.opacity > 0
    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "black"
        opacity: attach.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; enabled: attach.open; onClicked: attach.close() }
    }

    Sheet {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(48 + 72 + 24 + 40) + Theme.bottomInset
        open: attach.open
        onClosed: attach.close()

        Row {
            width: parent.width
            spacing: Theme.u(8)
            ActionTile {
                width: (parent.width - 2 * parent.spacing) / 3
                text: qsTr("Camera")
                icon: "camera"
                onClicked: { attach.close(); attach.camera() }
            }
            ActionTile {
                width: (parent.width - 2 * parent.spacing) / 3
                text: qsTr("Photos")
                icon: "sun"
                onClicked: attach.pick(true)
            }
            ActionTile {
                width: (parent.width - 2 * parent.spacing) / 3
                text: qsTr("Files")
                icon: "folder"
                onClicked: attach.pick(false)
            }
        }
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("%1 sees only what you pick.").arg(App.name)
            size: 13
            color: Theme.textSecondary
        }
    }
}
