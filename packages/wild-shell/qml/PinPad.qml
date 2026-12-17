import QtQuick
import WildShell
import WildShell.Backend

// Six PIN diamonds over a 3 x 4 keypad of 76pt rounded-square keys, as on
// the start-up unlock screen. Digits also come from a hardware keyboard.
//
// Polish doc L1 to L4, L6, L7: a diamond pops in past full size and settles;
// a deleted digit's diamond shrinks back to its outline; keys light the moment they
// are touched and fade out slowly, so fast typing leaves a short trail; a
// wrong PIN shakes the dots. With Hide key presses (L7) nothing lights or
// moves, and only the haptic says a key went down.
FocusScope {
    id: pad
    // Settings > Security > Scramble PIN layout: the digits in a new order
    // each time the pad appears, so smudges and onlookers learn nothing.
    readonly property var digitsInOrder: ["1", "2", "3", "4", "5", "6", "7", "8", "9", "0"]
    property var keyOrder: ["1", "2", "3", "4", "5", "6", "7", "8", "9", "del", "0", "enter"]
    function shuffleKeys() {
        if (!Style.scramblePin) {
            keyOrder = ["1", "2", "3", "4", "5", "6", "7", "8", "9", "del", "0", "enter"]
            return
        }
        const d = digitsInOrder.slice()
        for (let i = d.length - 1; i > 0; i--) {
            const j = Math.floor(Math.random() * (i + 1))
            const t = d[i]; d[i] = d[j]; d[j] = t
        }
        keyOrder = d.slice(0, 9).concat(["del", d[9], "enter"])
    }
    onVisibleChanged: if (visible) shuffleKeys()
    Component.onCompleted: shuffleKeys()
    property string pin: ""
    // A PIN of 6 or more digits checks itself as its last digit lands
    // (lock/autoConfirm, on by default); the Enter key at the bottom right
    // still sends a PIN at any length. Settings keeps the
    // length (lock/pinLength) for the dots; one it never wrote (0) is the 6
    // digits the images start with.
    readonly property int known: Power.pinLength
    readonly property bool autoConfirm: known >= 6 && Power.pinAutoConfirm
    property int length: known >= 4 ? Math.min(known, 12) : 6
    property bool busy: false
    readonly property bool quiet: Style.lockHideKeyPresses
    signal submitted(string pin)

    function clear() { pin = "" }
    // L4: three swings of 10 points, dying away over 400 ms, then the dots
    // empty (LockScreen shows why under them).
    function shake() {
        Haptics.error()
        shakeAnim.restart()
    }
    // L5: the dots flash the accent once as the PIN is accepted.
    function accept() {
        Haptics.success()
        flash.restart()
    }

    implicitWidth: Theme.u(318)
    implicitHeight: dots.height + Theme.u(34) + keys.height

    function press(d) {
        if (busy || pin.length >= 64) return
        pin += d
        // L6: a PIN of six or more digits confirms itself.
        if (autoConfirm && pin.length >= length) submitted(pin)
    }
    function back() {
        if (busy) return
        pin = pin.slice(0, -1)
    }

    Keys.onPressed: (event) => {
        if (event.key >= Qt.Key_0 && event.key <= Qt.Key_9) {
            Haptics.tick()
            press(String(event.key - Qt.Key_0))
            event.accepted = true
        } else if (event.key === Qt.Key_Backspace) {
            back()
            event.accepted = true
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            if (pin.length > 0) submitted(pin)
            event.accepted = true
        }
    }

    Row {
        id: dots
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: Theme.u(18)
        transform: Translate { id: shakeX }
        // The diamonds turn inside their own cells, so the row keeps its
        // spacing.
        Repeater {
            model: pad.length
            // Diamonds (PIN entry board): 11 point squares turned 45
            // degrees with 2 point corners. Entered ones are solid white;
            // empty ones a soft white outline, which reads over any
            // wallpaper.
            Item {
                id: dot
                required property int index
                readonly property bool filled: index < pad.pin.length
                width: Theme.u(11)
                height: width
                Item {
                    anchors.fill: parent
                    rotation: 45

                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.u(2)
                        color: "transparent"
                        border.width: Math.max(1, Theme.u(1.5))
                        border.color: Qt.rgba(1, 1, 1, 0.55)
                        opacity: 1 - fill.opacity
                    }
                    Rectangle {
                        id: fill
                        anchors.fill: parent
                        radius: Theme.u(2)
                        color: flash.running ? flashColour.value : "#ffffff"
                        scale: grow.value
                        opacity: dot.filled ? 1 : 0
                        Behavior on opacity {
                            enabled: !pad.quiet
                            NumberAnimation { duration: Motion.effectsFastMs; easing.type: Motion.effectsEasing }
                        }
                    }
                }
                // L1: from nothing, launched so it peaks at 1.25 and settles
                // by about 180 ms. L2: shrinks to 0.6 as it fades to the ring.
                Spring {
                    id: grow
                    token: Motion.spatialFast
                    precision: 0.002
                    to: 1
                }
                onFilledChanged: {
                    if (pad.quiet) {
                        grow.jump(1)
                    } else if (filled) {
                        grow.jump(0)
                        grow.release(1, 34)
                    } else {
                        grow.release(0.6)
                    }
                }
            }
        }
    }

    // L5's accent flash, one colour across the dots.
    SequentialAnimation {
        id: flash
        ColorAnimation { target: flashColour; property: "value"; from: "#ffffff"; to: Theme.accent; duration: Motion.effectsFastMs; easing.type: Motion.effectsEasing }
        ColorAnimation { target: flashColour; property: "value"; to: "#ffffff"; duration: Motion.effectsDefaultMs; easing.type: Motion.effectsEasing }
    }
    QtObject { id: flashColour; property color value: "#ffffff" }

    SequentialAnimation {
        id: shakeAnim
        NumberAnimation { target: shakeX; property: "x"; to: Theme.u(10); duration: Motion.none ? 0 : 50; easing.type: Easing.OutSine }
        NumberAnimation { target: shakeX; property: "x"; to: -Theme.u(8); duration: Motion.none ? 0 : 75; easing.type: Easing.InOutSine }
        NumberAnimation { target: shakeX; property: "x"; to: Theme.u(6); duration: Motion.none ? 0 : 75; easing.type: Easing.InOutSine }
        NumberAnimation { target: shakeX; property: "x"; to: -Theme.u(3.5); duration: Motion.none ? 0 : 75; easing.type: Easing.InOutSine }
        NumberAnimation { target: shakeX; property: "x"; to: Theme.u(1.5); duration: Motion.none ? 0 : 60; easing.type: Easing.InOutSine }
        NumberAnimation { target: shakeX; property: "x"; to: 0; duration: Motion.none ? 0 : 85; easing.type: Easing.InSine }
        // Three swings over 420 ms, then the digits clear at 520 ms (behaviour
        // spec, PIN entry).
        PauseAnimation { duration: Motion.none ? 0 : 100 }
        ScriptAction { script: pad.clear() }
    }

    Grid {
        id: keys
        anchors.top: dots.bottom
        anchors.topMargin: Theme.u(34)
        anchors.horizontalCenter: parent.horizontalCenter
        columns: 3
        rowSpacing: Theme.u(14)

        Repeater {
            model: pad.keyOrder
            Item {
                id: cell
                required property string modelData
                readonly property bool digit: modelData !== "enter" && modelData !== "del"
                // The board's grid: 44 in from each side of 390, rows 76 high.
                width: Theme.u(302 / 3)
                height: Theme.u(76)

                // L3 and the PIN entry board: a glass key that flashes white
                // the moment it is touched, presses in, and throws a ring
                // that grows and fades, so fast typing leaves a short trail.
                Item {
                    id: key
                    visible: cell.digit
                    anchors.centerIn: parent
                    width: Theme.u(76)
                    height: width
                    scale: press.value
                    property real lit: 0
                    Rectangle {
                        id: ring
                        anchors.centerIn: parent
                        width: parent.width + 2 * ringSize
                        height: width
                        radius: Theme.cornerFor(width)
                        color: "transparent"
                        border.width: Theme.u(2)
                        border.color: Qt.rgba(1, 1, 1, 0.45 * ringFade)
                        property real ringSize: 0
                        property real ringFade: 0
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.cornerFor(width)
                        color: Qt.rgba(1, 1, 1, 0.10 + 0.52 * key.lit)
                    }
                    Text {
                        anchors.centerIn: parent
                        text: cell.modelData
                        color: Qt.tint(Theme.wallText, Qt.rgba(20 / 255, 22 / 255, 24 / 255, key.lit))
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(28)
                        font.weight: Theme.weight(Font.Light)
                    }
                    Spring {
                        id: press
                        token: Motion.spatialFast
                        precision: 0.001
                        to: digitTap.pressed && !pad.quiet ? 0.92 : 1
                    }
                    ParallelAnimation {
                        id: hit
                        NumberAnimation { target: key; property: "lit"; from: 1; to: 0; duration: Motion.none ? 0 : 450; easing.type: Easing.OutCubic }
                        NumberAnimation { target: ring; property: "ringSize"; from: 0; to: Theme.u(16); duration: Motion.none ? 0 : 450; easing.type: Easing.OutCubic }
                        NumberAnimation { target: ring; property: "ringFade"; from: 1; to: 0; duration: Motion.none ? 0 : 450; easing.type: Easing.OutQuad }
                    }
                    Connections {
                        target: digitTap
                        function onPressedChanged() {
                            if (pad.quiet) return
                            if (digitTap.pressed) {
                                hit.stop()
                                key.lit = 1
                            } else {
                                hit.restart()
                            }
                        }
                    }
                }
                // Enter: the accent key, as the board's, dimmed until there
                // is a digit to send.
                Rectangle {
                    visible: cell.modelData === "enter"
                    anchors.centerIn: parent
                    width: Theme.u(76)
                    height: width
                    radius: Theme.cornerFor(width)
                    color: Theme.accent
                    opacity: pad.pin.length > 0 ? 1 : 0.5
                    scale: enterPress.value
                    Spring {
                        id: enterPress
                        token: Motion.spatialFast
                        precision: 0.001
                        to: enterTap.pressed && !pad.quiet ? 0.92 : 1
                    }
                    Glyph {
                        anchors.centerIn: parent
                        path: "M5 12h14M13 6l6 6-6 6"
                        size: Theme.u(28)
                        color: Theme.accentInk
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Enter")
                }
                TapHandler {
                    id: enterTap
                    enabled: cell.modelData === "enter" && !pad.busy
                    onPressedChanged: if (pressed && pad.pin.length > 0) Haptics.tick()
                    onTapped: if (pad.pin.length > 0) pad.submitted(pad.pin)
                }
                TapHandler {
                    id: digitTap
                    enabled: cell.digit
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    onPressedChanged: if (pressed) Haptics.tick()
                    onTapped: pad.press(cell.modelData)
                }

                Glyph {
                    color: Theme.wallText
                    visible: cell.modelData === "del"
                    anchors.centerIn: parent
                    path: Glyphs.backspace
                    size: Theme.u(28)
                    opacity: delTap.pressed && !pad.quiet ? 0.6 : 1
                }
                // L2: holding delete clears the dots right to left, 25 ms
                // apart.
                TapHandler {
                    id: delTap
                    enabled: cell.modelData === "del"
                    longPressThreshold: 0.4
                    onPressedChanged: if (pressed && pad.pin.length > 0) Haptics.tick()
                    onTapped: pad.back()
                    onLongPressed: clearAll.start()
                }
                Timer {
                    id: clearAll
                    interval: 25
                    repeat: true
                    onTriggered: {
                        pad.back()
                        if (pad.pin.length === 0) stop()
                    }
                }
            }
        }
    }
}
