import QtQuick
import Wild.Ui
import WildSettings.Backend

// Accessibility. Each switch is the setting the system already reads:
// enable-animations (the shell and Wild.Ui read it), GNOME's high
// contrast and screen reader keys, and style.conf a11y/* for what only
// Wild OS draws. A choice the phone cannot act on yet says so.
Page {
    id: page
    title: qsTr("Accessibility")

    IniFile { id: style; name: "style" }

    property bool animations: Sys.gsetting("org.gnome.desktop.interface", "enable-animations") !== "false"
    property bool contrast: Sys.gsetting("org.gnome.desktop.a11y.interface", "high-contrast") === "true"
    property bool reader: Sys.gsetting("org.gnome.desktop.a11y.applications", "screen-reader-enabled") === "true"
    readonly property bool hasOrca: Sys.has("orca")
    readonly property bool bold: style.revision >= 0 && style.boolValue("a11y/boldText", false)
    // Set when Wild.Ui's Theme follows a11y/boldText and a11y/highContrast.
    readonly property bool uiFollows: typeof Theme.boldText !== "undefined"

    function setReader(on) {
        Sys.setGsetting("org.gnome.desktop.a11y.applications", "screen-reader-enabled", on ? "true" : "false")
        page.reader = on
        // gnome-session starts Orca at login from the key; now is now.
        // Orca 48 asks xkbcomp about DISPLAY at start and stops without one.
        if (on) Sys.start("sh", ["-c", "DISPLAY=${DISPLAY:-:0} setsid orca --replace >/dev/null 2>&1 < /dev/null &"], () => {})
        else Sys.start("pkill", ["-x", "orca"], () => {})
    }

    Heading { text: qsTr("Vision") }

    Group {
        SwitchRow {
            objectName: "a11y-reader"
            glyph: "speech"
            title: qsTr("Screen reader")
            subtitle: page.hasOrca ? qsTr("Orca reads windows and keyboard focus aloud. It cannot read what you touch yet.")
                                   : qsTr("Not installed on this phone")
            enabled: page.hasOrca
            checked: page.reader
            onToggled: (on) => page.setReader(on)
        }
        GlyphRow {
            glyph: "scale"
            title: qsTr("Text size")
            subtitle: Math.round(Style.textScale * 100) === 100 ? qsTr("Standard") : qsTr("%1% bigger").arg(Math.round(Style.textScale * 100) - 100)
            onClicked: page.pageStack.push(Qt.resolvedUrl("DisplayPage.qml"))
        }
        SwitchRow {
            objectName: "a11y-bold"
            glyph: "bold"
            title: qsTr("Bold text")
            subtitle: page.uiFollows ? qsTr("Heavier text in Wild OS apps and the shell") : qsTr("Saved. Wild OS apps do not draw bold text yet.")
            checked: page.bold
            onToggled: (on) => style.setValue("a11y/boldText", on)
        }
        SwitchRow {
            objectName: "a11y-contrast"
            glyph: "contrast"
            title: qsTr("High contrast")
            subtitle: qsTr("Stronger edges and text colours in apps that support it")
            checked: page.contrast
            onToggled: (on) => {
                Sys.setGsetting("org.gnome.desktop.a11y.interface", "high-contrast", on ? "true" : "false")
                style.setValue("a11y/highContrast", on)
                page.contrast = on
            }
        }
        GlyphRow {
            glyph: "invert"
            title: qsTr("Colour inversion")
            subtitle: qsTr("Not available yet. The compositor cannot invert the screen.")
            chevron: false
            interactive: false
            enabled: false
        }
    }

    Heading { text: qsTr("Motion") }

    Group {
        SwitchRow {
            objectName: "a11y-motion"
            glyph: "motion"
            title: qsTr("Remove animations")
            subtitle: qsTr("Screens change without sliding or zooming")
            checked: !page.animations
            onToggled: (on) => {
                Sys.setGsetting("org.gnome.desktop.interface", "enable-animations", on ? "false" : "true")
                page.animations = !on
            }
        }
    }

    Heading { text: qsTr("Hearing and touch") }

    Group {
        GlyphRow {
            icon: "vibrate"
            title: qsTr("Sound and vibration")
            subtitle: qsTr("Ring, vibrate and silent")
            onClicked: page.pageStack.push(Qt.resolvedUrl("SoundPage.qml"))
        }
        GlyphRow {
            glyph: "keyboard"
            title: qsTr("Keyboard")
            subtitle: qsTr("Key vibration and typing help")
            onClicked: page.pageStack.push(Qt.resolvedUrl("KeyboardPage.qml"))
        }
        GlyphRow {
            glyph: "gesture"
            title: qsTr("Gestures")
            subtitle: qsTr("Swipes and button shortcuts")
            onClicked: page.pageStack.push(Qt.resolvedUrl("GesturesPage.qml"))
        }
    }

    Note {
        text: qsTr("Remove animations applies to new windows; Settings itself follows it the next time it opens.")
    }
}
