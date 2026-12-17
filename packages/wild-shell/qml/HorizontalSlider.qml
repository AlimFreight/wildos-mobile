import QtQuick
import WildShell
import WildShell.Backend

// The pull-down's brightness and volume sliders (Controls and Shade boards):
// 44pt high, radius 12, a translucent dark track and an accent fill with a
// square leading edge that never drops under 14 percent, so the 20pt glyph
// at its start always sits on the accent.
//
// Under the finger the fill follows the
// drag every frame; a tap glides there; pulling past either end stretches
// the slider and it springs back (polish doc M4). Held, it grows 8% taller,
// and reaching either end plays the edge haptic (P5, H5).
Item {
    id: slider
    property int value: 50
    property string glyph
    signal moved(int value)

    height: Theme.u(44)
    opacity: enabled ? 1 : 0.4

    readonly property real minimum: 0.14
    property real shown: 0
    property bool dragging: false
    readonly property real overshoot: bounce.value
    // 0 or 1 while the finger holds it at an end, -1 otherwise.
    property int atEnd: -1

    Spring { id: bounce; token: Motion.bounce; to: 0 }
    PressScale { id: grow; depth: 1.08; precision: 0.001; pressed: drag.active || hold.pressed }

    Binding on shown {
        when: !slider.dragging && !glide.running
        value: slider.value / 100
        restoreMode: Binding.RestoreNone
    }
    NumberAnimation {
        id: glide
        target: slider
        property: "shown"
        duration: Theme.ms(240)
        easing.type: Easing.Bezier
        easing.bezierCurve: Theme.curve
    }

    readonly property real stretch: {
        const d = Math.abs(overshoot)
        return d === 0 ? 0 : Theme.u(18) * (1 - 1 / (d / Theme.u(60) + 1))
    }
    transform: Scale {
        origin.x: slider.overshoot > 0 ? 0 : slider.width
        origin.y: slider.height / 2
        xScale: 1 + slider.stretch / slider.width
        yScale: (1 - 0.25 * slider.stretch / slider.height) * grow.value
    }

    Rectangle {
        anchors.fill: parent
        radius: Theme.u(12)
        color: Theme.panelTile
    }
    Rectangle {
        id: fill
        width: slider.width * Math.max(slider.minimum, slider.shown)
        height: parent.height
        color: Theme.accent
        topLeftRadius: Theme.u(12)
        bottomLeftRadius: Theme.u(12)
        // Square at the leading edge until it reaches the track's corner.
        readonly property real endRadius: Math.max(0, Theme.u(12) - (slider.width - width))
        topRightRadius: endRadius
        bottomRightRadius: endRadius
    }

    Glyph {
        x: Theme.u(14)
        anchors.verticalCenter: parent.verticalCenter
        path: slider.glyph
        size: Theme.u(20)
        color: "#13161b"
    }

    function emitShown() {
        const v = Math.round(shown * 100)
        if (v !== value) moved(v)
    }

    DragHandler {
        id: drag
        target: null
        // Sideways only, so a pull down that starts here still moves the panel.
        yAxis.enabled: false
        enabled: slider.enabled
        // A little more than the vertical slider's one pixel, so a pull
        // down with a sideways wobble stays the panel's.
        dragThreshold: Theme.u(6)
        property real startShown: 0
        onActiveChanged: {
            if (active) {
                glide.stop()
                startShown = slider.shown
                slider.dragging = true
                slider.atEnd = -1
            } else {
                slider.dragging = false
                bounce.release(0)
            }
        }
        onTranslationChanged: {
            if (!active) return
            const want = startShown + translation.x / slider.width
            slider.shown = Math.max(0, Math.min(1, want))
            bounce.follow(want > 1 ? (want - 1) * slider.width : want < 0 ? want * slider.width : 0)
            const end = want >= 1 ? 1 : want <= 0 ? 0 : -1
            if (end !== slider.atEnd) {
                slider.atEnd = end
                if (end >= 0) Haptics.edge()
            }
            slider.emitShown()
        }
    }
    TapHandler {
        id: hold
        enabled: slider.enabled
        onTapped: (point) => {
            const target = Math.max(0, Math.min(1, point.position.x / slider.width))
            glide.from = slider.shown
            glide.to = target
            glide.restart()
            slider.moved(Math.round(target * 100))
        }
    }
}
