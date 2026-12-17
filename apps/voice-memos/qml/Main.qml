import QtQuick
import QtQuick.Window
import QtMultimedia
import Wild.Ui
import Wild.Platform

// Voice Memos: the "Recordings" screen behind the Prompt board, with a
// record button. The microphone comes from the platform's broker, which
// asks the person the first time ("It asked because you tapped Record.").
Window {
    id: win
    width: 390
    height: 844
    visible: true
    color: Theme.bgApp
    title: qsTr("Voice Memos")

    Binding { target: Theme; property: "screenWidth"; value: win.width }
    FollowStyle {}

    property string playingFile: ""
    property string removing: ""

    Microphone {
        id: mic
        onFinished: library.reload()
    }

    MediaPlayer {
        id: player
        audioOutput: AudioOutput {}
        onPlaybackStateChanged: if (playbackState === MediaPlayer.StoppedState) win.playingFile = ""
    }

    Label {
        id: title
        x: Theme.u(22)
        y: Theme.u(34 + 20)
        text: qsTr("Recordings")
        size: 34
        weight: 600
        tracking: -0.015
        lineHeightMode: Text.FixedHeight
        lineHeight: Theme.fs(40)
        Accessible.role: Accessible.Heading
    }

    ListView {
        id: list
        anchors.top: title.bottom
        anchors.topMargin: Theme.u(10)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(22)
        anchors.rightMargin: Theme.u(22)
        anchors.bottom: controls.top
        clip: true
        model: library.recordings
        delegate: RecordingRow {
            required property var modelData
            width: list.width
            height: implicitHeight
            recording: modelData
            playing: win.playingFile === modelData.file
            onPlay: {
                if (playing) {
                    player.stop()
                } else {
                    player.source = "file://" + modelData.file
                    win.playingFile = modelData.file
                    player.play()
                }
            }
            onRemove: win.removing = modelData.file
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(40)
            width: parent.width
            visible: list.count === 0 && !mic.recording
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("Your recordings show up here.")
            size: 15
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
        }
    }

    Column {
        id: controls
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(36)
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - Theme.u(44)
        spacing: Theme.u(16)

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            visible: text.length > 0
            wrapMode: Text.WordWrap
            size: 15
            color: mic.error.length > 0 ? Theme.textDestructive : Theme.textPrimary
            text: {
                if (mic.recording) {
                    const s = Math.floor(mic.seconds)
                    return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0")
                }
                switch (mic.error) {
                case "denied": return qsTr("Voice Memos is not allowed to use the microphone. You can change that in Settings, Privacy and security.")
                case "switched-off": return qsTr("The microphone is switched off for all apps. Turn it on in quick controls.")
                case "absent": return qsTr("This phone has no microphone Voice Memos can use.")
                case "": return ""
                default: return qsTr("Recording could not start.")
                }
            }
        }

        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Theme.u(76)
            height: width
            Accessible.role: Accessible.Button
            Accessible.name: mic.recording ? qsTr("Stop recording") : qsTr("Record")

            AccentFill {
                anchors.fill: parent
                visible: !mic.recording
                opacity: mic.starting ? 0.6 : 1
            }
            Rectangle {
                anchors.fill: parent
                visible: mic.recording
                radius: width / 2
                color: Theme.surface2
                border.color: Theme.border
                border.width: 1
            }
            Icon {
                anchors.centerIn: parent
                visible: !mic.recording
                name: "microphone"
                size: 30
                color: Theme.accentInk
            }
            Rectangle {
                anchors.centerIn: parent
                visible: mic.recording
                width: Theme.u(24)
                height: width
                radius: Theme.u(5)
                color: Theme.textDestructive
            }
            Pressable {
                anchors.fill: parent
                radius: width / 2
                onClicked: mic.recording ? mic.stop()
                                         : mic.start(library.nextName, qsTr("It asked because you tapped Record."))
            }
        }
    }

    // Delete confirmation: a sheet that says what happens.
    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: win.removing.length > 0 ? 0.5 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; onClicked: win.removing = "" }
    }
    Sheet {
        open: win.removing.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(230)
        onClosed: win.removing = ""
        Label {
            width: parent.width
            text: qsTr("Delete this recording?")
            size: 20
            weight: 600
        }
        Button {
            width: parent.width
            text: qsTr("Delete")
            style: "destructive"
            onClicked: {
                library.remove(win.removing)
                win.removing = ""
            }
        }
        Button {
            width: parent.width
            text: qsTr("Keep it")
            style: "secondary"
            onClicked: win.removing = ""
        }
    }
}
