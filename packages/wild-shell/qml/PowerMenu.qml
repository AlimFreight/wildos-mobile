import QtQuick
import QtQuick.Effects
import WildShell
import WildShell.Backend
import Wild.Ui as WUi

// Hold power (PowerMenu board): the wallpaper blurs and dims, and a column
// of four gapped rows grows out of the power key on the right edge: Power
// off, Restart, Lockdown and Emergency, only Emergency in colour. Power off
// and Restart turn into a slide to confirm at the same height, so a pocket
// cannot do it; Lockdown locks the phone with
// notifications hidden until the PIN is typed; Emergency offers the call.
// A tap on the dim, the power key again or the screen going off closes it.
// Holding Restart for 500 ms offers safe mode instead (Store apps stay off
// until the next restart). With power/pinToPowerOff on, Power off and
// Restart from the locked menu ask for the PIN before the slide.
Item {
    id: menu
    property bool shown: false
    // menu, pin, confirmOff, confirmRestart, confirmSafe, lockdown, sos
    property string mode: "menu"
    // The slide the PIN pad leads to.
    property string afterPin: ""
    // The lock screen keeps the count of wrong PINs and the wait they earn.
    property Item lockScreen
    // Power off or Restart was confirmed: the screen goes to black and the
    // logo while logind takes the phone down.
    property string ending: ""
    // The status bar stays over the dim, as on the board; it says Locked
    // when the menu opened over the lock screen.
    property bool locked: false
    readonly property bool needed: shown || dim.opacity > 0 || ending !== ""
    signal emergency()
    signal lockdown()

    function open() {
        if (shown) {
            close()
            return
        }
        ending = ""
        mode = "menu"
        shown = true
        forceActiveFocus()
    }
    function close() {
        shown = false
        slide.reset()
        menuPin.clear()
    }
    function ask(confirmMode) {
        if (locked && Power.pinToPowerOff) {
            afterPin = confirmMode
            menuPin.clear()
            mode = "pin"
            menuPin.forceActiveFocus()
        } else {
            mode = confirmMode
        }
    }

    Binding {
        target: Power
        property: "powerMenuShown"
        value: menu.shown
    }
    Connections {
        target: Power
        function onPowerMenuCloseRequested() { menu.close() }
    }
    Connections {
        target: Auth
        enabled: menu.mode === "pin"
        function onVerified(ok) {
            if (ok) {
                Haptics.success()
                if (menu.lockScreen) menu.lockScreen.rightPin(menuPin.pin.length)
                menu.mode = menu.afterPin
            } else {
                menuPin.shake()
                menuPin.clear()
                if (menu.lockScreen) menu.lockScreen.wrongPin()
            }
        }
    }

    focus: true
    Keys.onEscapePressed: close()
    Keys.onBackPressed: close()

    Connections {
        target: Power
        function onScreenOnChanged() { if (!Power.screenOn) menu.close() }
    }

    // The wallpaper, blurred once (not animated: polish doc M7), under a dim.
    Item {
        id: dim
        anchors.fill: parent
        opacity: menu.ending !== "" ? 1 : menu.shown ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Motion.effectsDefaultMs; easing.type: Motion.effectsEasing } }

        Wallpaper {
            id: wall
            anchors.fill: parent
            visible: false
            dimTop: 0
            dimBottom: 0
        }
        MultiEffect {
            source: wall
            anchors.fill: parent
            blurEnabled: true
            blur: 1
            blurMax: 48
            scale: grow.value
            Spring {
                id: grow
                token: Motion.spatialSlow
                precision: 0.0005
                to: menu.shown ? 1.06 : 1
            }
        }
        Rectangle {
            anchors.fill: parent
            color: menu.ending !== "" ? "black" : Qt.rgba(8 / 255, 9 / 255, 11 / 255, 0.55)
        }
        // Not behind the PIN pad, where a tap between the keys would
        // close the menu.
        MouseArea {
            anchors.fill: parent
            enabled: menu.shown && menu.mode !== "pin"
            onClicked: menu.close()
        }
    }

    // Where the power key is: the right edge, a little under a third down.
    StatusBar {
        anchors.left: parent.left
        anchors.right: parent.right
        locked: menu.locked
        opacity: menu.ending !== "" ? 0 : dim.opacity
        visible: opacity > 0
    }

    Rectangle {
        anchors.right: parent.right
        y: Math.round(parent.height * 0.29)
        width: Theme.u(4)
        height: Theme.u(52)
        topLeftRadius: Theme.u(4)
        bottomLeftRadius: Theme.u(4)
        color: "white"
        opacity: menu.shown && menu.mode === "menu" ? 0.85 : 0
        Behavior on opacity { NumberAnimation { duration: Motion.effectsDefaultMs } }
    }

    // The four rows (PowerMenu board, build brief): a column that grows out
    // of the power key on the right edge, at its height. Rows 58px with 3px
    // gaps, 16px corners outside and 4px inside, a translucent dark fill
    // over the blurred wallpaper; only Emergency is in colour.
    readonly property real keyY: Math.round(height * 0.29)
    // The row picked last, where the slide to confirm takes its place.
    property real pickedY: keyY
    Item {
        id: card
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(12)
        y: menu.keyY
        width: Math.min(Theme.u(248), parent.width - Theme.u(24))
        height: rows.height
        visible: opacity > 0.01
        opacity: menu.shown && menu.mode === "menu" && menu.ending === "" ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Motion.effectsFastMs; easing.type: Motion.effectsEasing } }
        // Grows from the key: the top right corner, on the soft spring.
        transformOrigin: Item.TopRight
        scale: Motion.reduced ? 1 : cardScale.value
        Spring {
            id: cardScale
            token: Motion.soft
            precision: 0.001
            to: card.opacity > 0 ? 1 : 0.6
        }
        MouseArea { anchors.fill: parent }

        Column {
            id: rows
            width: parent.width
            spacing: Theme.u(3)
            Repeater {
                id: rowList
                // Lockdown leaves when Settings > Security > Lock screen
                // turns it off.
                model: [
                    { key: "off", text: qsTr("Power off"), glyph: Glyphs.power },
                    { key: "restart", text: qsTr("Restart"), glyph: WUi.Icons.restart },
                    { key: "lockdown", text: qsTr("Lockdown"), glyph: WUi.Icons.lock },
                    { key: "sos", text: qsTr("Emergency"), glyph: WUi.Icons.warning }
                ].filter(t => t.key !== "lockdown" || Style.lockdownInMenu)
                delegate: Item {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool first: index === 0
                    readonly property bool last: index === rowList.count - 1
                    readonly property bool danger: modelData.key === "sos"
                    readonly property color ink: danger ? "#ffb4b0" : Theme.wallText
                    width: rows.width
                    height: Theme.u(58)
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.text

                    // Each row a little after the one before, out of the key.
                    property bool arrived: false
                    Timer {
                        interval: Motion.stagger(row.index) * 1.5
                        running: card.opacity > 0 && !row.arrived
                        onTriggered: {
                            row.arrived = true
                            arrive.release(1)
                        }
                    }
                    Connections {
                        target: menu
                        function onShownChanged() {
                            if (menu.shown) {
                                row.arrived = false
                                arrive.jump(0)
                            }
                        }
                    }
                    Spring {
                        id: arrive
                        token: Motion.soft
                        precision: 0.001
                        to: 1
                    }
                    PressScale { id: press; pressed: tap.pressed }

                    Rectangle {
                        anchors.fill: parent
                        transformOrigin: Item.Right
                        scale: press.value
                        opacity: Motion.reduced ? (row.arrived ? 1 : 0) : Math.max(0, Math.min(1, arrive.value))
                        transform: Translate { x: Motion.reduced ? 0 : (1 - arrive.value) * Theme.u(24) }
                        readonly property real outer: Theme.u(16)
                        readonly property real inner: Theme.u(4)
                        topLeftRadius: row.first ? outer : inner
                        topRightRadius: row.first ? outer : inner
                        bottomLeftRadius: row.last ? outer : inner
                        bottomRightRadius: row.last ? outer : inner
                        color: row.danger ? Qt.rgba(229 / 255, 72 / 255, 77 / 255, 0.30)
                                          : Qt.rgba(30 / 255, 33 / 255, 40 / 255, 0.78)
                        Glyph {
                            x: Theme.u(18)
                            anchors.verticalCenter: parent.verticalCenter
                            size: Theme.u(22)
                            path: row.modelData.glyph
                            color: row.ink
                        }
                        Text {
                            x: Theme.u(54)
                            anchors.verticalCenter: parent.verticalCenter
                            text: row.modelData.text
                            color: row.ink
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.u(16)
                            font.weight: Theme.weight(Font.DemiBold)
                        }
                    }
                    MouseArea {
                        id: tap
                        anchors.fill: parent
                        pressAndHoldInterval: 500
                        onPressAndHold: {
                            if (row.modelData.key !== "restart") return
                            Haptics.lift()
                            menu.pickedY = card.y + row.y
                            menu.ask("confirmSafe")
                        }
                        onClicked: {
                            const key = row.modelData.key
                            Haptics.tick()
                            menu.pickedY = card.y + row.y
                            if (key === "off") menu.ask("confirmOff")
                            else if (key === "restart") menu.ask("confirmRestart")
                            else if (key === "sos") menu.mode = "sos"
                            else if (key === "lockdown") {
                                Haptics.success()
                                menu.mode = "lockdown"
                                menu.lockdown()
                            }
                        }
                    }
                }
            }
        }
    }

    // Slide to power off or restart.
    Column {
        id: confirm
        readonly property bool showing: menu.shown && (menu.mode === "confirmOff" || menu.mode === "confirmRestart"
                                                       || menu.mode === "confirmSafe")
        x: Theme.u(12)
        width: parent.width - Theme.u(24)
        // The picked row turns into the track, at the same height.
        y: menu.pickedY
        spacing: Theme.u(14)
        visible: opacity > 0.01
        opacity: showing && menu.ending === "" ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Motion.effectsFastMs; easing.type: Motion.effectsEasing } }
        onShowingChanged: if (showing) slide.reset()

        Item {
            id: slide
            width: parent.width
            height: Theme.u(58)
            readonly property real travel: width - knob.width - Theme.u(2)
            readonly property real progress: travel > 0 ? Math.max(0, Math.min(1, knobX.value / travel)) : 0
            function reset() { knobX.jump(0) }

            Rectangle {
                anchors.fill: parent
                radius: Theme.u(16)
                color: Qt.rgba(30 / 255, 33 / 255, 40 / 255, 0.78)
                clip: true
                Rectangle {
                    width: knob.x + knob.width + Theme.u(6)
                    height: parent.height
                    radius: parent.radius
                    color: Qt.rgba(1, 1, 1, 0.1)
                }
                Text {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: Theme.u(20)
                    text: menu.mode === "confirmSafe" ? qsTr("Slide for safe mode")
                        : menu.mode === "confirmRestart" ? qsTr("Slide to restart") : qsTr("Slide to power off")
                    color: Theme.wallText
                    opacity: Math.max(0, 1 - slide.progress * 2.2) * (0.55 + 0.45 * shimmer.value)
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(17)
                    font.weight: Theme.weight(Font.DemiBold)
                    // The hint breathes while the slider waits for a finger.
                    QtObject { id: shimmer; property real value: 1 }
                    SequentialAnimation {
                        running: confirm.showing && !knobDrag.active && !Motion.reduced
                        loops: Animation.Infinite
                        NumberAnimation { target: shimmer; property: "value"; to: 0.2; duration: 1200; easing.type: Easing.InOutSine }
                        NumberAnimation { target: shimmer; property: "value"; to: 1; duration: 1200; easing.type: Easing.InOutSine }
                    }
                }
            }
            Spring {
                id: knobX
                token: Motion.spatialFast
                to: 0
            }
            Rectangle {
                id: knob
                // Past either end the knob gives with growing resistance
                // (rubber band), and springs back when let go.
                x: Theme.u(1) + (knobX.value < 0 ? Motion.rubber(knobX.value, slide.width)
                               : knobX.value > slide.travel ? slide.travel + Motion.rubber(knobX.value - slide.travel, slide.width)
                               : knobX.value)
                y: Theme.u(1)
                width: Theme.u(56)
                height: Theme.u(56)
                radius: Theme.u(16)
                color: "#ffffff"
                Glyph {
                    anchors.centerIn: parent
                    size: Theme.u(24)
                    path: menu.mode === "confirmOff" ? Glyphs.power : WUi.Icons.restart
                    color: "#13161b"
                }
                DragHandler {
                    id: knobDrag
                    target: null
                    yAxis.enabled: false
                    property real start: 0
                    property bool past: false
                    onActiveChanged: {
                        if (active) {
                            start = knobX.value
                            past = false
                        } else if (slide.progress >= 0.92) {
                            knobX.jump(slide.travel)
                            menu.ending = menu.mode === "confirmSafe" ? "safe"
                                : menu.mode === "confirmRestart" ? "restart" : "off"
                            menu.shown = false
                            endTimer.restart()
                        } else {
                            knobX.release(0)
                        }
                    }
                    onTranslationChanged: {
                        if (!active) return
                        knobX.follow(start + translation.x)
                        const p = slide.progress >= 0.92
                        if (p !== past) {
                            past = p
                            Haptics.crossed(p)
                        }
                    }
                }
            }
        }
        Text {
            visible: menu.mode === "confirmSafe"
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("Restarts with apps from the Store turned off, until you restart again.")
            color: Theme.wallTextSecondary
            font.family: Theme.fontUi
            font.weight: Theme.weight(Font.Normal)
            font.pixelSize: Theme.u(14)
        }
        // A plain text Cancel (the board), with a full-size tap area.
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            height: Theme.u(44)
            verticalAlignment: Text.AlignVCenter
            text: qsTr("Cancel")
            color: Theme.wallText
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(16)
            font.weight: Theme.weight(Font.Medium)
            Accessible.role: Accessible.Button
            Accessible.name: text
            MouseArea {
                anchors.fill: parent
                anchors.margins: -Theme.u(12)
                onClicked: {
                    Haptics.tick()
                    menu.mode = "menu"
                }
            }
        }
    }

    // Require PIN to power off: the PIN pad in front of the slide.
    Column {
        id: pinAsk
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.round(parent.height * 0.2)
        spacing: Theme.u(26)
        visible: opacity > 0.01
        opacity: menu.shown && menu.mode === "pin" ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Motion.effectsFastMs; easing.type: Motion.effectsEasing } }
        readonly property bool waiting: menu.lockScreen ? menu.lockScreen.waiting : false
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            width: menu.width - Theme.u(64)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: pinAsk.waiting
                ? qsTr("Try again in %1").arg(Math.floor(menu.lockScreen.waitLeft / 60) + ":"
                                              + String(menu.lockScreen.waitLeft % 60).padStart(2, "0"))
                : menu.afterPin === "confirmOff" ? qsTr("Enter PIN to power off") : qsTr("Enter PIN to restart")
            color: Theme.wallText
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(20)
            font.weight: Theme.weight(Font.DemiBold)
        }
        PinPad {
            id: menuPin
            anchors.horizontalCenter: parent.horizontalCenter
            busy: Auth.busy
            visible: !pinAsk.waiting
            focus: menu.mode === "pin"
            onSubmitted: (pin) => Auth.verify(pin)
        }
        // A plain text Cancel (the board), with a full-size tap area.
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            height: Theme.u(44)
            verticalAlignment: Text.AlignVCenter
            text: qsTr("Cancel")
            color: Theme.wallText
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(16)
            font.weight: Theme.weight(Font.Medium)
            Accessible.role: Accessible.Button
            Accessible.name: text
            MouseArea {
                anchors.fill: parent
                anchors.margins: -Theme.u(12)
                onClicked: {
                    Haptics.tick()
                    menu.mode = "menu"
                }
            }
        }
    }

    // Locked down.
    Rectangle {
        x: Theme.u(24)
        width: parent.width - Theme.u(48)
        y: Math.round(parent.height * 0.39)
        height: lockCol.height + Theme.u(44)
        radius: Theme.u(22)
        color: Qt.rgba(26 / 255, 29 / 255, 35 / 255, 0.9)
        visible: opacity > 0.01
        opacity: menu.shown && menu.mode === "lockdown" ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Motion.effectsFastMs } }
        MouseArea { anchors.fill: parent }
        Column {
            id: lockCol
            y: Theme.u(22)
            width: parent.width - Theme.u(44)
            x: Theme.u(22)
            spacing: Theme.u(10)
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Theme.u(52)
                height: width
                radius: Theme.u(16)
                color: "#2a2d31"
                Glyph {
                    color: Theme.wallText
                    anchors.centerIn: parent
                    size: Theme.u(26)
                    path: WUi.Icons.lock
                }
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Locked down")
                color: Theme.wallText
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(17)
                font.weight: Theme.weight(Font.DemiBold)
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: qsTr("Notifications are hidden until you unlock with your PIN.")
                color: Theme.wallTextSecondary
                font.family: Theme.fontUi
                font.weight: Theme.weight(Font.Normal)
                font.pixelSize: Theme.u(14)
                lineHeight: Theme.u(20)
                lineHeightMode: Text.FixedHeight
            }
            Item { width: 1; height: Theme.u(4) }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: doneText.implicitWidth + Theme.u(40)
                height: Theme.u(44)
                radius: Theme.u(14)
                color: "white"
                scale: donePress.value
                PressScale { id: donePress; pressed: doneTap.pressed }
                Text {
                    id: doneText
                    anchors.centerIn: parent
                    text: qsTr("Done")
                    color: Theme.accentInk
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(15)
                    font.weight: Theme.weight(Font.DemiBold)
                }
                TapHandler { id: doneTap; onTapped: menu.close() }
            }
        }
    }

    // Emergency.
    Column {
        x: Theme.u(16)
        width: parent.width - Theme.u(32)
        y: Math.round(parent.height * 0.36)
        spacing: Theme.u(10)
        visible: opacity > 0.01
        opacity: menu.shown && menu.mode === "sos" ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Motion.effectsFastMs } }
        Rectangle {
            width: parent.width
            height: Theme.u(72)
            radius: Theme.u(22)
            color: "#e2513f"
            scale: sosPress.value
            PressScale { id: sosPress; pressed: sosTap.pressed }
            Row {
                anchors.centerIn: parent
                spacing: Theme.u(12)
                Glyph {
                    color: Theme.wallText
                    anchors.verticalCenter: parent.verticalCenter
                    size: Theme.u(22)
                    path: WUi.Icons.phone
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Call emergency services")
                    color: Theme.wallText
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(17)
                    font.weight: Theme.weight(Font.DemiBold)
                }
            }
            TapHandler {
                id: sosTap
                onTapped: {
                    menu.close()
                    menu.emergency()
                }
            }
        }
        // A plain text Cancel (the board), with a full-size tap area.
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            height: Theme.u(44)
            verticalAlignment: Text.AlignVCenter
            text: qsTr("Cancel")
            color: Theme.wallText
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(16)
            font.weight: Theme.weight(Font.Medium)
            Accessible.role: Accessible.Button
            Accessible.name: text
            MouseArea {
                anchors.fill: parent
                anchors.margins: -Theme.u(12)
                onClicked: {
                    Haptics.tick()
                    menu.mode = "menu"
                }
            }
        }
    }

    // The fade to black first, so the phone does not go down mid-frame.
    Timer {
        id: endTimer
        interval: Motion.effectsDefaultMs + 60
        onTriggered: {
            if (menu.ending === "off") Power.powerOff()
            else if (menu.ending === "restart") Power.restart()
            else if (menu.ending === "safe") Power.restartSafeMode()
            stuck.restart()
        }
    }
    // logind refused (an inhibitor, no permission): the screen comes back.
    Timer {
        id: stuck
        interval: 10000
        onTriggered: menu.ending = ""
    }

    Column {
        anchors.centerIn: parent
        spacing: Theme.u(22)
        visible: menu.ending !== ""
        opacity: dim.opacity
        Image {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Theme.u(64)
            height: width
            sourceSize: Qt.size(width * 2, height * 2)
            source: "qrc:/qt/qml/WildShell/assets/spark.svg"
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: menu.ending === "off" ? qsTr("Shutting down") : qsTr("Restarting")
            color: Theme.wallTextSecondary
            font.family: Theme.fontUi
            font.weight: Theme.weight(Font.Normal)
            font.pixelSize: Theme.u(14)
        }
    }
}
