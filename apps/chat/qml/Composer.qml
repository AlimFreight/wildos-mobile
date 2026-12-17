import QtQuick
import Wild.Ui
import WildChat.Backend

// The composer row from the Conversation board: + button, a 46 point field
// with a #c58ee0 caret, and the round send button. With nothing typed the
// send button records a voice message instead; while recording, the row
// shows the time and loudness with a bin to drop it and the arrow to send.
Item {
    id: composer
    property alias text: field.text
    property var chatId: 0
    property bool canAttach: true
    property bool editing: false
    property string placeholder: qsTr("Message")
    signal send(string text)
    signal attach()
    signal typed()
    signal recording()
    signal voice(string path, int seconds, string waveform)
    signal voiceError(string error)

    readonly property bool ready: field.text.trim().length > 0
    readonly property bool voiceMode: !ready && !editing

    function focusField() { field.forceActiveFocus() }

    height: Math.max(Theme.u(8 + 46 + 10), box.height + Theme.u(18))

    VoiceRecorder {
        id: recorder
        onFinished: (path, seconds, waveform) => composer.voice(path, seconds, waveform)
        onErrorChanged: if (error.length > 0) composer.voiceError(error)
        onRecordingChanged: if (recording) composer.recording()
    }
    Timer {
        interval: 5000
        repeat: true
        running: recorder.recording
        onTriggered: composer.recording()
    }

    property double lastTyped: 0
    Connections {
        target: field
        function onTextChanged() {
            const now = Date.now()
            if (field.text.length > 0 && now - composer.lastTyped > 5000) {
                composer.lastTyped = now
                composer.typed()
            }
        }
    }

    Rectangle {
        id: plus
        visible: !recorder.recording
        x: Theme.u(12)
        width: Theme.u(44)
        height: width
        anchors.bottom: box.bottom
        anchors.bottomMargin: (Theme.u(46) - height) / 2
        radius: width / 2
        color: Theme.surface2
        opacity: composer.canAttach ? 1 : 0.4
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Add attachment")
        Icon {
            anchors.centerIn: parent
            name: "plus"
            size: 22
            }
        Pressable {
            anchors.fill: parent
            radius: width / 2
            enabled: composer.canAttach
            onClicked: composer.attach()
        }
    }

    Rectangle {
        id: box
        visible: !recorder.recording
        anchors.left: plus.right
        anchors.leftMargin: Theme.u(10)
        anchors.right: sendButton.left
        anchors.rightMargin: Theme.u(10)
        y: Theme.u(8)
        height: Math.min(Theme.u(140), Math.max(Theme.u(46), field.contentHeight + Theme.u(22)))
        radius: Theme.u(14)
        color: Theme.surface1
        border.color: Theme.border
        border.width: 1

        Label {
            visible: field.text.length === 0 && field.preeditText.length === 0
            x: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            text: composer.placeholder
            size: 17
            color: Theme.textSecondary
        }
        Flickable {
            id: scroller
            x: Theme.u(18)
            width: parent.width - 2 * x
            height: Math.min(field.contentHeight, parent.height - Theme.u(16))
            anchors.verticalCenter: parent.verticalCenter
            contentHeight: field.contentHeight
            clip: true
            interactive: contentHeight > height
            onContentHeightChanged: if (contentHeight > height) contentY = contentHeight - height

            TextEdit {
                id: field
                width: scroller.width
                color: Theme.textPrimary
                font.family: Theme.fontUi
                font.pixelSize: Theme.fs(17)
                wrapMode: TextEdit.Wrap
                selectionColor: Theme.selection
                textFormat: TextEdit.PlainText
                cursorDelegate: Rectangle {
                    width: Theme.u(2)
                    color: Theme.selection
                    visible: field.activeFocus
                    SequentialAnimation on opacity {
                        running: !Theme.reducedMotion && field.activeFocus
                        loops: Animation.Infinite
                        PropertyAction { value: 1 }
                        PauseAnimation { duration: 500 }
                        PropertyAction { value: 0 }
                        PauseAnimation { duration: 500 }
                    }
                }
                TextSelection {}
            }
        }
    }

    // Recording: bin, red dot, time, the live level.
    Item {
        id: recordRow
        visible: recorder.recording
        anchors.left: parent.left
        anchors.right: sendButton.left
        anchors.rightMargin: Theme.u(10)
        y: Theme.u(8)
        height: Theme.u(46)
        Item {
            id: bin
            x: Theme.u(12)
            width: Theme.u(44)
            height: width
            anchors.verticalCenter: parent.verticalCenter
            Icon { anchors.centerIn: parent; name: "trash"; size: 22; color: Theme.textDestructive }
            MouseArea { anchors.fill: parent; onClicked: recorder.stop(false) }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Delete recording")
        }
        Rectangle {
            id: dot
            anchors.left: bin.right
            anchors.leftMargin: Theme.u(10)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(10)
            height: width
            radius: width / 2
            color: "#ff5f6d"
            SequentialAnimation on opacity {
                running: recorder.recording && !Theme.reducedMotion
                loops: Animation.Infinite
                NumberAnimation { to: 0.3; duration: 600 }
                NumberAnimation { to: 1; duration: 600 }
            }
        }
        Label {
            id: clock
            anchors.left: dot.right
            anchors.leftMargin: Theme.u(10)
            anchors.verticalCenter: parent.verticalCenter
            readonly property int secs: Math.floor(recorder.seconds)
            text: Math.floor(secs / 60) + ":" + String(secs % 60).padStart(2, "0")
            size: 17
            font.features: { "tnum": 1 }
        }
        Rectangle {
            anchors.left: clock.right
            anchors.leftMargin: Theme.u(14)
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(Theme.u(4), (parent.width - x - Theme.u(8)) * Math.min(1, recorder.level * 2.5))
            height: Theme.u(6)
            radius: height / 2
            color: Theme.accent
            Behavior on width { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
        }
    }

    Item {
        id: sendButton
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(12)
        anchors.bottom: box.bottom
        anchors.bottomMargin: 0
        width: Theme.u(46)
        height: width
        Accessible.role: Accessible.Button
        Accessible.name: recorder.recording ? qsTr("Send voice message") : composer.voiceMode ? qsTr("Record a voice message") : composer.editing ? qsTr("Save") : qsTr("Send")

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: Theme.surface2
        }
        AccentFill {
            anchors.fill: parent
            opacity: composer.ready || recorder.recording ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.ms(200) } }
        }
        Icon {
            anchors.centerIn: parent
            visible: !composer.voiceMode || recorder.recording
            name: composer.editing ? "check" : "arrow"
            size: 22
            color: Theme.accentInk
        }
        Icon {
            anchors.centerIn: parent
            visible: composer.voiceMode && !recorder.recording
            name: "microphone"
            size: 22
            color: recorder.starting ? Theme.textSecondary : Theme.textPrimary
        }
        Pressable {
            anchors.fill: parent
            radius: width / 2
            onClicked: {
                if (recorder.recording) recorder.stop(true)
                else if (composer.voiceMode) recorder.start(qsTr("It asked because you tapped the microphone in a chat."))
                else composer.send(field.text)
            }
        }
    }
}
