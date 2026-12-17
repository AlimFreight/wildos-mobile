import QtQuick
import Wild.Ui
import WildSettings.Backend

// Gestures, from docs/gestures.md: Wild OS uses Android's gesture
// navigation. Most are fixed, as on a Pixel; double-tap to wake is a
// switch shown only where the hardware can do it (shell.conf
// power/doubleTapWake, when the shell's capabilities file says
// doubleTapWake=true).
Page {
    id: page
    title: qsTr("Gestures")

    IniFile { id: shell; name: "shell" }
    readonly property bool canDoubleTap: Sys.shellCan("doubleTapWake")

    component Fact: GlyphRow {
        chevron: false
        interactive: false
    }

    Heading { text: qsTr("Navigation") }

    Group {
        Fact { glyph: "gesture"; title: qsTr("Go home"); subtitle: qsTr("Swipe up from the bottom edge") }
        Fact { glyph: "grid"; title: qsTr("Recent apps"); subtitle: qsTr("Swipe up from the bottom and hold") }
        Fact { glyph: "repeat"; title: qsTr("Switch apps"); subtitle: qsTr("Swipe sideways along the bottom bar") }
        Fact { icon: "back"; title: qsTr("Go back"); subtitle: qsTr("Swipe in from the left or right edge") }
        Fact { icon: "bell"; title: qsTr("Notifications and controls"); subtitle: qsTr("Pull down from the top. Pull again for all controls.") }
        Fact { icon: "apps"; title: qsTr("All apps"); subtitle: qsTr("Swipe up on the home screen") }
    }

    Heading { text: qsTr("Buttons") }

    Group {
        Fact { icon: "power"; title: qsTr("Power menu"); subtitle: qsTr("Hold the power button: Power off, Restart, Emergency") }
        Fact { icon: "camera"; title: qsTr("Open the camera"); subtitle: qsTr("Press the power button twice, even when locked") }
        Fact { glyph: "photo"; title: qsTr("Screenshot"); subtitle: qsTr("Press power and volume down together") }
    }

    Heading { text: qsTr("Screen") }

    Group {
        SwitchRow {
            objectName: "gestures-doubletap"
            glyph: "gesture"
            title: qsTr("Double-tap to wake")
            visible: page.canDoubleTap
            subtitle: qsTr("Tap the screen twice while it is off to see the lock screen")
            checked: shell.revision >= 0 && shell.boolValue("power/doubleTapWake", true)
            onToggled: (on) => shell.setValue("power/doubleTapWake", on)
        }
        Fact { icon: "moon"; title: qsTr("Turn the screen off"); subtitle: qsTr("Double-tap empty space on the home or lock screen") }
        Fact { icon: "rotate"; title: qsTr("Rotate when locked"); subtitle: qsTr("Turn the phone, then tap the rotate button that appears") }
    }
}
