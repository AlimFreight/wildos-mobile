import QtQuick
import WildShell
import WildShell.Backend

// 60pt rounded-square button on a card surface (lock screen torch and
// camera).
// Pressed it gives to 0.96 (polish doc T1); a tap that switches it (the
// torch) plays the toggle haptic as it changes (H2).
Rectangle {
    id: button
    property string glyph
    property bool on: false
    signal clicked()

    width: Theme.u(60)
    height: width
    radius: Theme.cornerFor(width)
    scale: press.value
    color: on ? "#ffffff" : (tap.pressed ? Theme.wallSurface2 : Theme.wallSurface1)
    Behavior on color { ColorAnimation { duration: Motion.effectsFastMs; easing.type: Motion.effectsEasing } }

    PressScale { id: press; pressed: tap.pressed }

    property bool tapped: false
    onOnChanged: if (tapped) {
        tapped = false
        Haptics.toggle()
    }

    Glyph {
        anchors.centerIn: parent
        path: button.glyph
        size: Theme.u(26)
        color: button.on ? Theme.textOnLight : Theme.wallText
    }

    TapHandler {
        id: tap
        onTapped: {
            button.tapped = true
            button.clicked()
            Qt.callLater(() => button.tapped = false)
        }
    }
}
