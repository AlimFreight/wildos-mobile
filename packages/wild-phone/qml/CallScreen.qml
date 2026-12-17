import QtQuick
import Wild.Ui
import WildPhone.Backend

// The InCall board (v3): call timer chip and network line, the caller's
// tile, name and number, six square controls and a full-width End call.
// Incoming calls show Decline and Accept in place of the controls. Slides
// up over the dialer (560 ms on the curve, fade 400 ms).
Item {
    id: screen
    readonly property bool shown: Calls.inCall
    readonly property bool incoming: Calls.state === "incoming"
    property bool keypad: false
    property string tones: ""
    property string note: ""

    // y of the board's bottom edge in this window: on the phone the shell's
    // home bar holds the last 24 points.
    readonly property real boardBottom: height + (Theme.bottomInset > 0 ? 0 : Theme.u(24))

    readonly property string phonePath: "M22 16.9v3a2 2 0 0 1-2.2 2 19.8 19.8 0 0 1-8.6-3.1 19.5 19.5 0 0 1-6-6A19.8 19.8 0 0 1 2.1 4.2 2 2 0 0 1 4.1 2h3a2 2 0 0 1 2 1.7c.1 1 .4 1.9.7 2.8a2 2 0 0 1-.5 2.1L8 9.9a16 16 0 0 0 6 6l1.3-1.3a2 2 0 0 1 2.1-.4c.9.3 1.8.6 2.8.7a2 2 0 0 1 1.7 2z"

    function clock(s) {
        const m = Math.floor(s / 60), r = s % 60
        return (m < 10 ? "0" : "") + m + ":" + (r < 10 ? "0" : "") + r
    }
    readonly property string status: {
        switch (Calls.state) {
        case "dialing": return qsTr("Calling…")
        case "ringing": return qsTr("Ringing…")
        case "incoming": return qsTr("Incoming call")
        case "held": return qsTr("On hold")
        case "ended": return qsTr("Call ended")
        }
        return clock(Calls.seconds)
    }
    // Only what is known: the codec is not reported by ModemManager, so
    // "HD voice" shows in demo mode alone.
    readonly property string network: Platform.demo ? qsTr("Mobile network · HD voice")
        : Modem.operatorName.length > 0 && Modem.operatorName !== Calls.name
          ? qsTr("Mobile network · %1").arg(Modem.operatorName) : qsTr("Mobile network")

    function explain(text) {
        note = text
        noteTimer.restart()
    }

    onShownChanged: if (!shown) { keypad = false; tones = ""; note = "" }

    visible: opacity > 0
    opacity: shown ? 1 : 0
    enabled: shown
    Behavior on opacity { NumberAnimation { duration: Theme.ms(400); easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
    transform: Translate {
        y: screen.shown ? 0 : screen.height
        Behavior on y { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
    }

    Timer { id: noteTimer; interval: 3500; onTriggered: screen.note = "" }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }
    MouseArea { anchors.fill: parent }

    // Timer chip and network: 20 under the status bar, 20 from the sides.
    Item {
        id: topRow
        x: Theme.u(20)
        y: Theme.topInset + Theme.u(20)
        width: parent.width - 2 * x
        height: Theme.u(32)

        Rectangle {
            id: chip
            readonly property bool live: Calls.state === "active"
            height: parent.height
            width: chipRow.width + Theme.u(24)
            radius: Theme.u(10)
            color: live ? "#1f3a2b" : Theme.surface2
            Row {
                id: chipRow
                anchors.centerIn: parent
                spacing: Theme.u(8)
                Rectangle {
                    visible: chip.live
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.u(8)
                    height: width
                    radius: width / 2
                    color: "#3ddc84"
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: screen.status
                    size: 13
                    weight: 700
                    color: chip.live ? "#8ff0b0" : Theme.textPrimary
                    font.features: { "tnum": 1 }
                }
            }
        }
        Label {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, parent.width - chip.width - Theme.u(12))
            horizontalAlignment: Text.AlignRight
            text: screen.network
            size: 13
            color: Theme.textSecondary
            elide: Text.ElideRight
        }
    }

    // Who: an 84 point tile with the initial, name and number.
    Item {
        id: who
        x: Theme.u(22)
        y: topRow.y + topRow.height + Theme.u(34)
        width: parent.width - 2 * x
        height: Theme.u(84)

        Item {
            id: tile
            width: Theme.u(84)
            height: width
            Avatar {
                id: hashed
                visible: false
                name: Calls.name
            }
            Rectangle {
                anchors.fill: parent
                radius: Theme.u(22)
                color: Platform.demo ? hashed.tones[0] : hashed.tones[hashed.toneIndex]
            }
            Label {
                anchors.centerIn: parent
                text: hashed.initial
                size: 36
                weight: 600
                font.pixelSize: Theme.u(36)
            }
        }
        Column {
            anchors.left: tile.right
            anchors.leftMargin: Theme.u(16)
            anchors.right: parent.right
            anchors.verticalCenter: tile.verticalCenter
            spacing: Theme.u(2)
            Label {
                width: parent.width
                text: screen.keypad && screen.tones.length > 0 ? screen.tones : Calls.name
                size: 34
                weight: screen.keypad && screen.tones.length > 0 ? 300 : 600
                tracking: -0.015
                lineHeight: Theme.fs(38)
                lineHeightMode: Text.FixedHeight
                elide: screen.keypad ? Text.ElideLeft : Text.ElideRight
            }
            Label {
                width: parent.width
                visible: text.length > 0
                text: Calls.label.length > 0 ? Calls.label + " · " + Calls.number
                    : Calls.number !== Calls.name ? Calls.number : ""
                size: 16
                color: Theme.textSecondary
                elide: Text.ElideRight
            }
        }
    }

    // The other person's voice: 40 bars in the accent gradient, moving with
    // the real loudness of the call (VoiceLevel), louder in the middle and
    // rippling out. "<name> is speaking" only while the level is speech.
    // With no level to read (call audio that never passes through the
    // phone's sound server), the bars lie flat and dim, with no caption.
    Item {
        id: voiceArea
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: who.bottom
        anchors.bottom: controls.top
        visible: !screen.incoming && !screen.keypad

        Binding {
            target: Voice
            property: "active"
            value: screen.shown && Calls.state === "active" && (Platform.demo || Qt.application.state === Qt.ApplicationActive)
        }

        Column {
            anchors.centerIn: parent
            spacing: Theme.u(18)

            Row {
                id: bars
                anchors.horizontalCenter: parent.horizontalCenter
                height: Theme.u(130)
                spacing: Theme.u(4)
                opacity: Voice.available ? 1 : 0.35
                Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
                readonly property var shape: [18, 17, 19, 25, 28, 28, 39, 31, 36, 61, 61, 44, 74, 75, 90, 83, 96, 64, 67, 99,
                                              112, 95, 108, 95, 91, 68, 52, 53, 50, 75, 58, 62, 42, 33, 32, 29, 28, 29, 25, 23]
                readonly property var colours: ["#8faaff", "#92a9fd", "#94a7fc", "#97a6fa", "#9aa4f9", "#9ca3f7", "#9fa2f6", "#a2a0f4",
                                                "#a59ff3", "#a79df1", "#aa9cf0", "#ad9bee", "#af99ec", "#b298eb", "#b596e9", "#b895e8",
                                                "#ba94e6", "#bd92e5", "#c091e3", "#c28fe2", "#c58ee0", "#c88fdc", "#cb91d8", "#ce92d4",
                                                "#d194d0", "#d495cc", "#d697c8", "#d998c4", "#dc9ac0", "#df9bbc", "#e29cb8", "#e59eb3",
                                                "#e89faf", "#eba1ab", "#eea2a7", "#f0a4a3", "#f3a59f", "#f6a79b", "#f9a897", "#fcaa93"]
                Repeater {
                    model: 40
                    delegate: Rectangle {
                        required property int index
                        readonly property int age: Math.round(Math.abs(index - 19.5))
                        readonly property real level: Voice.history.length > age ? Voice.history[age] : 0
                        anchors.verticalCenter: parent.verticalCenter
                        width: Theme.u(4)
                        height: Voice.available ? Math.max(Theme.u(4), Theme.u(bars.shape[index]) * (0.15 + 0.85 * level)) : Theme.u(4)
                        radius: Theme.u(2)
                        color: bars.colours[index]
                    }
                }
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("%1 is speaking").arg(Calls.name)
                size: 15
                color: Theme.textSecondary
                opacity: Voice.speaking ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            }
        }
    }

    // Why a control is not available, said where the eye already is.
    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: controls.top
        anchors.bottomMargin: Theme.u(12)
        width: parent.width - Theme.u(32)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        opacity: screen.note.length > 0 ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        text: screen.note
        size: 13
        color: Theme.textSecondary
    }

    // Six square controls, 8 apart, 16 from the sides.
    Grid {
        id: controls
        visible: !screen.incoming && !screen.keypad
        x: Theme.u(16)
        anchors.bottom: endButton.top
        anchors.bottomMargin: Theme.u(12)
        width: parent.width - 2 * x
        columns: 3
        spacing: Theme.u(8)
        readonly property real cell: (width - 2 * spacing) / 3

        CallTile {
            width: controls.cell
            text: qsTr("Mute")
            path: "M12 2a3 3 0 0 1 3 3v6a3 3 0 0 1 -6 0v-6a3 3 0 0 1 3 -3zM5 10a7 7 0 0 0 14 0M12 17v4M8 21h8M3 3l18 18"
            checked: Calls.muted
            available: Calls.state === "active" || Calls.state === "dialing" || Calls.state === "ringing"
            onClicked: Calls.setMuted(!Calls.muted)
        }
        CallTile {
            width: controls.cell
            text: qsTr("Speaker")
            path: Icons.speaker
            checked: Calls.speaker
            onClicked: Calls.setSpeaker(!Calls.speaker)
        }
        CallTile {
            width: controls.cell
            text: qsTr("Keypad")
            path: "M6 3.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0 -2.8zM12 3.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0 -2.8zM18 3.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0 -2.8zM6 9.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0 -2.8zM12 9.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0 -2.8zM18 9.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0 -2.8zM6 15.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0 -2.8zM12 15.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0 -2.8zM18 15.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0 -2.8zM12 20.8a1.2 1.2 0 1 1 0 2.4a1.2 1.2 0 1 1 0 -2.4z"
            available: Calls.state === "active"
            onClicked: screen.keypad = true
            onUnavailableClicked: screen.explain(qsTr("The keypad sends tones once the call is answered."))
        }
        CallTile {
            width: controls.cell
            text: qsTr("Hold")
            path: "M7 4h2a1 1 0 0 1 1 1v14a1 1 0 0 1 -1 1h-2a1 1 0 0 1 -1 -1v-14a1 1 0 0 1 1 -1zM15 4h2a1 1 0 0 1 1 1v14a1 1 0 0 1 -1 1h-2a1 1 0 0 1 -1 -1v-14a1 1 0 0 1 1 -1z"
            available: Calls.canHold
            onUnavailableClicked: screen.explain(qsTr("Hold is not available with this phone's modem yet."))
        }
        CallTile {
            width: controls.cell
            text: qsTr("Add call")
            path: "M9 4a4 4 0 1 1 0 8a4 4 0 1 1 0 -8zM2 21a7 7 0 0 1 14 0M19 8v6M16 11h6"
            available: false
            onUnavailableClicked: screen.explain(qsTr("Adding a call is not available with this phone's modem yet."))
        }
        CallTile {
            width: controls.cell
            text: qsTr("Captions")
            path: "M5 5h14a3 3 0 0 1 3 3v8a3 3 0 0 1 -3 3h-14a3 3 0 0 1 -3 -3v-8a3 3 0 0 1 3 -3zM10 10.5a2.5 2.5 0 1 0 0 3M17 10.5a2.5 2.5 0 1 0 0 3"
            // Captions need speech recognition on the phone; there is none
            // yet, and call audio never leaves the phone to be transcribed.
            available: false
            onUnavailableClicked: screen.explain(qsTr("Captions need speech recognition on this phone, which is not installed."))
        }
    }

    // Tones during a call, in place of the controls.
    Column {
        visible: screen.keypad
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: endButton.top
        anchors.bottomMargin: Theme.u(12)
        spacing: Theme.u(12)
        Grid {
            anchors.horizontalCenter: parent.horizontalCenter
            columns: 3
            rowSpacing: Theme.u(10)
            columnSpacing: Theme.u(24)
            Repeater {
                model: [["1", ""], ["2", "ABC"], ["3", "DEF"], ["4", "GHI"], ["5", "JKL"], ["6", "MNO"],
                        ["7", "PQRS"], ["8", "TUV"], ["9", "WXYZ"], ["*", ""], ["0", "+"], ["#", ""]]
                delegate: DialKey {
                    required property var modelData
                    digit: modelData[0]
                    letters: modelData[1]
                    size: 68
                    onPressed: { screen.tones += digit; Calls.sendTone(digit) }
                }
            }
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Hide keypad")
            size: 15
            weight: 600
            MouseArea {
                anchors.fill: parent
                anchors.margins: -Theme.u(14)
                onClicked: screen.keypad = false
            }
        }
    }

    // End call, full width; or Decline and Accept side by side.
    Row {
        id: endButton
        x: Theme.u(16)
        y: screen.boardBottom - Theme.u(14 + 5 + 10) - height
        width: parent.width - 2 * x
        height: Theme.u(64)
        spacing: Theme.u(8)
        Repeater {
            model: screen.incoming ? ["decline", "accept"] : ["end"]
            delegate: Item {
                id: action
                required property string modelData
                readonly property bool accept: modelData === "accept"
                width: screen.incoming ? (endButton.width - endButton.spacing) / 2 : endButton.width
                height: endButton.height
                Accessible.role: Accessible.Button
                Accessible.name: label.text
                Rectangle {
                    anchors.fill: parent
                    radius: Theme.u(16)
                    color: action.accept ? "#2fbf71" : "#e5484d"
                }
                Row {
                    anchors.centerIn: parent
                    spacing: Theme.u(10)
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        path: screen.phonePath
                        filled: true
                        size: 24
                        rotation: action.accept ? 0 : 135
                    }
                    Label {
                        id: label
                        anchors.verticalCenter: parent.verticalCenter
                        text: action.accept ? qsTr("Accept") : action.modelData === "decline" ? qsTr("Decline") : qsTr("End call")
                        size: 17
                        weight: 700
                    }
                }
                Pressable {
                    anchors.fill: parent
                    radius: Theme.u(16)
                    onClicked: action.accept ? Calls.accept() : Calls.hangup()
                }
            }
        }
    }
}
