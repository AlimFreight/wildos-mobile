import QtQuick
import QtQuick.Window
import WildShell
import WildShell.Backend

// The volume bar ("Volume bar" board): a key press brings a slim level in
// beside the volume keys, a bubble with the percentage riding its top, and
// a sliders button under it that opens every volume control. The level is
// WirePlumber's default output; the ringer is feedbackd's profile (ring,
// vibrate only, silent). It leaves after a few seconds without a key press
// or a touch; opened out, it stays until a tap outside.
Item {
    id: hud
    property bool showing: false
    property bool expanded: false
    property bool locked: false
    // Over the PIN pad ("PIN entry with volume" board): the same slim bar,
    // clear of the dots and the keys, with a close button in place of the
    // sliders, so nothing opens out over the pad and its touches never count
    // as key presses (behaviour spec, Volume bar).
    property bool compact: false
    // Stays mapped while it slides away.
    readonly property bool needed: showing || unmapTimer.running
    onShowingChanged: if (!showing) {
        expanded = false
        unmapTimer.restart()
    }
    Timer { id: unmapTimer; interval: Motion.effectsSlowMs + 100 }
    signal openSettings()

    // Where the bar takes touches, in window coordinates; the rest of the
    // window lets touches through to the app. Opened out it takes the whole
    // screen, so a tap outside closes it.
    readonly property rect inputRect: expanded ? Qt.rect(0, 0, width, height)
        : Qt.rect(bubble.x, column.y, width - bubble.x, column.height)

    function poke() {
        showing = true
        if (!expanded) hideTimer.restart()
    }

    // The camera in front ("" for none): it takes a key's first press as
    // its shutter, and hands it back if its setting says no.
    property string cameraApp: ""

    // Power (power.cpp) decides what a key does in each state; what
    // reaches here is a volume step. H1 on each, H5 at either end.
    function step(direction) {
        System.volumeKey(direction)
        if (direction !== 0 && level > 0 && level < 100) Haptics.tick()
        poke()
    }
    Connections {
        target: Power
        function onVolumeKey(direction, repeat) {
            if (hud.cameraApp !== "" && direction !== 0) {
                if (!repeat) Power.cameraVolumeKey(hud.cameraApp, direction)
                return
            }
            hud.step(direction)
        }
        function onCameraDeclinedVolume(direction) { hud.step(direction) }
    }

    // Behaviour spec: the bar hides 2 s after the last press or touch, the
    // opened-out panel after 5 s with no touch.
    Timer {
        id: hideTimer
        interval: 2000
        onTriggered: if (!barDrag.active && !hud.expanded) hud.showing = false
    }
    Timer {
        id: panelIdle
        interval: 5000
        running: hud.expanded && !panelTouch.active
        onTriggered: hud.showing = false
    }

    readonly property int level: System.muted ? 0 : System.volume
    // P5: a sound wave fewer as it gets quieter, crossed out at nothing.
    function speakerGlyph(v) {
        if (System.muted || v === 0) return "M11 5L6 9H2v6h4l5 4zM22 9l-6 6M16 9l6 6"
        if (v < 34) return "M11 5L6 9H2v6h4l5 4z"
        if (v < 67) return "M11 5L6 9H2v6h4l5 4zM15.5 8.5a5 5 0 0 1 0 7"
        return Glyphs.speaker
    }
    property int lastEdge: -1
    onLevelChanged: {
        const e = level >= 100 ? 1 : level <= 0 ? 0 : -1
        if (e !== lastEdge) {
            lastEdge = e
            if (e >= 0 && showing) Haptics.edge()
        }
    }

    // Where the volume keys are: the right edge, about a fifth down.
    Rectangle {
        anchors.right: parent.right
        y: Math.round(hud.height * 0.209)
        width: Theme.u(3)
        height: Theme.u(110)
        topLeftRadius: Theme.u(3)
        bottomLeftRadius: Theme.u(3)
        color: Qt.rgba(1, 1, 1, 0.35)
        opacity: hud.showing && !hud.expanded ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Motion.effectsDefaultMs } }
    }

    // In from the edge on a spring (polish doc N4).
    Spring {
        id: slideIn
        token: Motion.spatialDefault
        to: hud.showing && !hud.expanded ? 0 : Theme.u(28)
    }

    Item {
        id: collapsed
        anchors.fill: parent
        opacity: hud.showing && !hud.expanded ? 1 : 0
        visible: opacity > 0.01
        Behavior on opacity { NumberAnimation { duration: Motion.effectsDefaultMs; easing.type: Motion.effectsEasing } }
        transform: Translate { x: slideIn.value }

        Column {
            id: column
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(10)
            y: Math.round(hud.height * 0.178)
            spacing: Theme.u(8)

            // The level, 48 x 200; it grows a little while held (P5).
            Item {
                id: bar
                width: Theme.u(48)
                height: Theme.u(200)
                scale: held.value
                PressScale { id: held; depth: 1.04; pressed: barDrag.active || barTap.pressed }
                Rectangle {
                    anchors.fill: parent
                    radius: Theme.u(16)
                    color: Qt.rgba(22 / 255, 24 / 255, 27 / 255, 0.82)
                    border.color: Qt.rgba(1, 1, 1, 0.1)
                    border.width: 1
                }
                SliderFill {
                    anchors.fill: parent
                    anchors.margins: 1
                    radius: Theme.u(16) - 1
                    fillHeight: (bar.height - 2) * shownLevel.value / 100
                }
                Spring {
                    id: shownLevel
                    token: Motion.spatialFast
                    precision: 0.2
                    to: hud.level
                }
                Glyph {
                    x: Theme.u(14)
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: Theme.u(14)
                    size: Theme.u(20)
                    // Dark on the white fill, white when the fill is below it.
                    color: hud.level > 12 ? Theme.textOnLight : Theme.wallText
                    path: hud.speakerGlyph(hud.level)
                }
                DragHandler {
                    id: barDrag
                    target: null
                    xAxis.enabled: false
                    dragThreshold: 0
                    property int startValue: 0
                    onActiveChanged: {
                        if (active) startValue = hud.level
                        hud.poke()
                    }
                    onTranslationChanged: {
                        if (!active) return
                        System.volume = Math.max(0, Math.min(100, Math.round(startValue - translation.y / bar.height * 100)))
                        hud.poke()
                    }
                }
                TapHandler {
                    id: barTap
                    onTapped: (point) => {
                        System.volume = Math.max(0, Math.min(100, Math.round(100 * (1 - point.position.y / bar.height))))
                        hud.poke()
                    }
                }
            }

            // Every volume control.
            Rectangle {
                width: Theme.u(48)
                height: width
                radius: Theme.cornerFor(width)
                color: Qt.rgba(22 / 255, 24 / 255, 27 / 255, 0.82)
                scale: openPress.value
                PressScale { id: openPress; pressed: openTap.pressed }
                Accessible.role: Accessible.Button
                Accessible.name: hud.compact ? qsTr("Hide volume") : qsTr("All volume controls")
                Glyph {
                    color: Theme.wallText
                    anchors.centerIn: parent
                    size: Theme.u(hud.compact ? 16 : 19)
                    strokeWidth: hud.compact ? 2 : 1.8
                    path: hud.compact ? "M18 6 6 18M6 6l12 12"
                        : "M4 21v-7M4 10V3M12 21v-9M12 8V3M20 21v-5M20 12V3M1 14h6M9 8h6M17 16h6"
                }
                TapHandler {
                    id: openTap
                    onTapped: {
                        if (hud.compact) {
                            hud.showing = false
                            return
                        }
                        hideTimer.stop()
                        hud.expanded = true
                    }
                }
            }
        }

        // The percentage, riding the top of the fill, 8pt to its left.
        Rectangle {
            id: bubble
            anchors.right: column.left
            anchors.rightMargin: Theme.u(8)
            y: column.y + Math.max(0, Math.min(bar.height - height, (bar.height - 2) * (1 - shownLevel.value / 100) - height / 2))
            height: Theme.u(30)
            width: Math.max(Theme.u(40), bubbleText.implicitWidth + Theme.u(20))
            radius: Theme.u(10)
            color: Qt.rgba(22 / 255, 24 / 255, 27 / 255, 0.86)
            border.color: Qt.rgba(1, 1, 1, 0.1)
            border.width: 1
            Text {
                id: bubbleText
                anchors.centerIn: parent
                text: System.muted ? qsTr("Muted") : hud.level + "%"
                color: Theme.wallText
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(13)
                font.weight: Theme.weight(Font.DemiBold)
            }
        }
    }

    // Opened out: a dim behind, and the panel grown from the bar's corner.
    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(8 / 255, 9 / 255, 11 / 255, 0.45)
        opacity: hud.expanded ? 1 : 0
        visible: opacity > 0.01
        Behavior on opacity { NumberAnimation { duration: Motion.effectsDefaultMs; easing.type: Motion.effectsEasing } }
        TapHandler { onTapped: hud.showing = false }
    }

    Rectangle {
        id: panel
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(10)
        y: Math.round(hud.height * 0.178)
        width: Math.min(Theme.u(330), hud.width - Theme.u(20))
        height: panelColumn.height + Theme.u(32)
        radius: Theme.u(22)
        color: Qt.rgba(22 / 255, 24 / 255, 27 / 255, 0.94)
        border.color: Qt.rgba(1, 1, 1, 0.1)
        border.width: 1
        transformOrigin: Item.TopRight
        opacity: hud.expanded ? 1 : 0
        visible: opacity > 0.01
        scale: panelGrow.value
        Behavior on opacity { NumberAnimation { duration: Motion.effectsFastMs; easing.type: Motion.effectsEasing } }
        Spring {
            id: panelGrow
            token: Motion.spatialDefault
            precision: 0.001
            to: hud.expanded ? 1 : 0.9
        }
        // Touches on the panel stay off the dim.
        TapHandler {}
        PointHandler {
            id: panelTouch
            onActiveChanged: if (!active) panelIdle.restart()
        }

        Column {
            id: panelColumn
            x: Theme.u(16)
            y: Theme.u(16)
            width: parent.width - Theme.u(32)
            spacing: Theme.u(14)

            Text {
                text: qsTr("Volume")
                color: Theme.wallText
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(17)
                font.weight: Theme.weight(Font.DemiBold)
            }

            Column {
                width: parent.width
                spacing: Theme.u(6)
                Item {
                    width: parent.width
                    height: mediaLabel.height
                    Text {
                        id: mediaLabel
                        text: qsTr("Media")
                        color: Theme.wallTextSecondary
                        font.family: Theme.fontUi
                        font.weight: Theme.weight(Font.Normal)
                        font.pixelSize: Theme.u(13)
                    }
                    Text {
                        anchors.right: parent.right
                        text: System.muted ? qsTr("Muted") : hud.level + "%"
                        color: Theme.wallTextSecondary
                        font.family: Theme.fontUi
                        font.weight: Theme.weight(Font.Normal)
                        font.pixelSize: Theme.u(13)
                    }
                }
                HorizontalSlider {
                    width: parent.width
                    glyph: hud.speakerGlyph(hud.level)
                    value: hud.level
                    onMoved: (v) => System.volume = v
                }
            }

            Column {
                width: parent.width
                spacing: Theme.u(8)
                Text {
                    text: qsTr("Ring and notifications")
                    color: Theme.wallTextSecondary
                    font.family: Theme.fontUi
                    font.weight: Theme.weight(Font.Normal)
                    font.pixelSize: Theme.u(13)
                }
                Rectangle {
                    width: parent.width
                    height: Theme.u(44)
                    radius: Theme.u(14)
                    color: Qt.rgba(1, 1, 1, 0.06)
                    Row {
                        x: Theme.u(4)
                        y: Theme.u(4)
                        spacing: Theme.u(4)
                        Repeater {
                            model: [
                                { mode: "ring", label: qsTr("Ring"), glyph: "M18 8a6 6 0 0 0-12 0c0 7-3 9-3 9h18s-3-2-3-9M13.7 21a2 2 0 0 1-3.4 0" },
                                { mode: "vibrate", label: qsTr("Vibrate"), glyph: "M9 3h6a2 2 0 0 1 2 2v14a2 2 0 0 1 -2 2h-6a2 2 0 0 1 -2 -2v-14a2 2 0 0 1 2 -2zM3 8v8M21 8v8" },
                                { mode: "silent", label: qsTr("Silent"), glyph: "M18 8a6 6 0 0 0-9.3-5M6 8c0 7-3 9-3 9h14M13.7 21a2 2 0 0 1-3.4 0M3 3l18 18" }
                            ]
                            Rectangle {
                                id: seg
                                required property var modelData
                                readonly property bool selected: System.ringer === modelData.mode
                                width: (panelColumn.width - Theme.u(16)) / 3
                                height: Theme.u(36)
                                radius: Theme.u(10)
                                color: selected ? "white" : "transparent"
                                Behavior on color { ColorAnimation { duration: Motion.effectsFastMs; easing.type: Motion.effectsEasing } }
                                scale: segPress.value
                                PressScale { id: segPress; pressed: segTap.pressed }
                                Accessible.name: modelData.label
                                Accessible.role: Accessible.Button
                                Row {
                                    anchors.centerIn: parent
                                    spacing: Theme.u(6)
                                    Glyph {
                                        anchors.verticalCenter: parent.verticalCenter
                                        size: Theme.u(15)
                                        path: seg.modelData.glyph
                                        color: seg.selected ? Theme.textOnLight : Qt.rgba(1, 1, 1, 0.7)
                                    }
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: seg.modelData.label
                                        color: seg.selected ? Theme.textOnLight : Qt.rgba(1, 1, 1, 0.7)
                                        font.family: Theme.fontUi
                                        font.pixelSize: Theme.u(13)
                                        font.weight: Theme.weight(Font.DemiBold)
                                    }
                                }
                                TapHandler {
                                    id: segTap
                                    onTapped: {
                                        if (!seg.selected) Haptics.toggle()
                                        System.ringer = seg.modelData.mode
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Text {
                visible: !hud.locked
                text: qsTr("Sound settings")
                color: Theme.wallAccentText
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(14)
                font.weight: Theme.weight(Font.DemiBold)
                height: Theme.u(32)
                verticalAlignment: Text.AlignVCenter
                TapHandler {
                    onTapped: {
                        hud.showing = false
                        hud.openSettings()
                    }
                }
            }
        }
    }
}
