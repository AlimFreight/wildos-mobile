import QtQuick
import QtMultimedia
import Wild.Ui
import WildChat.Backend

// A voice message inside its bubble: play and pause, the loudness drawn as
// bars that fill as it plays, and the time. The file is fetched on the
// first tap.
Item {
    id: voice
    property bool outgoing: false
    property int fileId: 0
    property url fileUrl
    property int duration: 0
    property var waveform: []
    property bool unheard: false
    property bool wantPlay: false
    signal startedPlaying()

    height: visible ? Theme.u(44) : 0
    readonly property color ink: outgoing ? Theme.accentInk : Theme.textPrimary
    readonly property real played: player.duration > 0 ? player.position / player.duration : 0
    readonly property bool playing: player.playbackState === MediaPlayer.PlayingState

    onFileUrlChanged: if (wantPlay && fileUrl.toString().length > 0) start()

    function start() {
        wantPlay = false
        player.source = fileUrl
        player.play()
        voice.startedPlaying()
    }

    MediaPlayer {
        id: player
        audioOutput: AudioOutput {}
    }

    Rectangle {
        id: button
        width: Theme.u(44)
        height: width
        radius: width / 2
        color: voice.outgoing ? Qt.rgba(0.08, 0.09, 0.1, 0.14) : Theme.surface3
        Icon {
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: voice.playing ? 0 : Theme.u(2)
            size: 20
            filled: true
            color: voice.ink
            path: voice.playing ? "M7 5h3v14H7zM14 5h3v14h-3z" : "M7 4.5v15l12-7.5z"
        }
        Rectangle {
            visible: voice.wantPlay
            anchors.fill: parent
            radius: width / 2
            color: "transparent"
            border.color: voice.ink
            border.width: Theme.u(2)
            opacity: 0.5
        }
        MouseArea {
            anchors.fill: parent
            onClicked: {
                if (voice.playing) player.pause()
                else if (player.source.toString().length > 0) player.play()
                else if (voice.fileUrl.toString().length > 0) voice.start()
                else { voice.wantPlay = true; Telegram.download(voice.fileId, 32) }
            }
        }
        Accessible.role: Accessible.Button
        Accessible.name: voice.playing ? qsTr("Pause") : qsTr("Play voice message")
    }

    Row {
        id: bars
        anchors.left: button.right
        anchors.leftMargin: Theme.u(10)
        anchors.right: time.left
        anchors.rightMargin: Theme.u(8)
        anchors.verticalCenter: parent.verticalCenter
        height: Theme.u(24)
        spacing: Theme.u(2)
        readonly property int count: Math.max(1, Math.floor((width + spacing) / (Theme.u(3) + spacing)))
        Repeater {
            model: bars.count
            Rectangle {
                required property int index
                readonly property real level: {
                    const w = voice.waveform
                    if (!w || w.length === 0) return 0.25
                    return w[Math.min(w.length - 1, Math.floor(index * w.length / bars.count))]
                }
                width: Theme.u(3)
                height: Math.max(Theme.u(3), bars.height * level)
                radius: width / 2
                anchors.verticalCenter: parent.verticalCenter
                color: voice.ink
                opacity: index / bars.count < voice.played ? 1 : 0.4
            }
        }
    }

    Row {
        id: time
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(5)
        Label {
            readonly property int secs: voice.playing || player.position > 0 ? Math.floor(player.position / 1000) : voice.duration
            text: Math.floor(secs / 60) + ":" + String(secs % 60).padStart(2, "0")
            size: 13
            color: voice.ink
            opacity: 0.8
        }
        Rectangle {
            visible: voice.unheard && !voice.outgoing
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(7)
            height: width
            radius: width / 2
            color: Theme.accent
        }
    }
}
