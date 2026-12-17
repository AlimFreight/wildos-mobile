import QtQuick
import Wild.Ui
import Wild.Platform
import Zignal

// The + sheet: photos and videos the person picks in the platform's file
// picker (the app sees only what was picked), and a voice note.
Item {
    id: root
    property bool open: false
    signal picked(var items)

    visible: open || settling.running
    Timer { id: settling; interval: Theme.moveMs }
    onOpenChanged: if (!open) settling.restart()

    // Leaving the screen for the picker or the microphone prompt is not
    // leaving the app; the window keeps Signal meanwhile.
    Binding { target: Shell; property: "busy"; value: files.busy || mic.starting || mic.recording }

    // Picked files stay open until sent; then the descriptors go.
    function releaseFiles() { files.release() }

    function typeOf(name) {
        const ext = name.toLowerCase().split(".").pop()
        return ({ jpg: "image/jpeg", jpeg: "image/jpeg", png: "image/png", webp: "image/webp", gif: "image/gif",
                  heic: "image/heic", mp4: "video/mp4", webm: "video/webm", mkv: "video/x-matroska",
                  mov: "video/quicktime" })[ext] || ""
    }

    FilePicker {
        id: files
        onPicked: (urls, names, kept) => {
            const items = []
            for (let i = 0; i < urls.length; i++) {
                const path = urls[i].toString().replace("file://", "")
                items.push({ path: path, fileName: names[i], contentType: root.typeOf(names[i]) })
            }
            root.picked(items)
            root.open = false
        }
        onFailed: (error) => status.text = error === "cancelled" ? "" : qsTr("The file picker is not available")
    }

    Microphone {
        id: mic
        onFinished: (file) => {
            root.picked([{ path: file, fileName: "voice-note.wav", contentType: "audio/wav", voice: true }])
            root.open = false
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: root.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; enabled: root.open; onClicked: root.open = false }
    }

    Sheet {
        id: sheet
        open: root.open
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(260)
        onClosed: root.open = false

        Button {
            width: parent.width
            style: "secondary"
            icon: "camera"
            busy: files.busy
            text: qsTr("Photos and videos")
            onClicked: {
                status.text = ""
                files.open({ mode: "open-multiple",
                             suffixes: ["jpg", "jpeg", "png", "webp", "gif", "heic", "mp4", "webm", "mkv", "mov"] })
            }
        }
        Button {
            width: parent.width
            style: mic.recording ? "destructive" : "secondary"
            icon: mic.recording ? "stop" : "microphone"
            busy: mic.starting
            text: mic.recording ? qsTr("Stop and add, %1 s").arg(Math.floor(mic.seconds))
                : mic.error === "denied" ? qsTr("Microphone not allowed")
                : mic.error === "switched-off" ? qsTr("Microphone is off in quick controls")
                : mic.error === "absent" ? qsTr("No microphone")
                : qsTr("Record a voice note")
            onClicked: {
                if (mic.recording) mic.stop()
                else mic.start("voice/note-" + Date.now() + ".wav", qsTr("You tapped Record a voice note."))
            }
        }
        Label {
            id: status
            width: parent.width
            visible: text.length > 0
            horizontalAlignment: Text.AlignHCenter
            size: 14
            color: Theme.textSecondary
        }
    }
}
