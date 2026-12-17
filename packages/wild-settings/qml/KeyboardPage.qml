import QtQuick
import Wild.Ui
import WildSettings.Backend

// The on-screen keyboard's settings: ~/.config/wildos/keyboard.conf, which
// wild-keyboard reads each time a text field opens it
// (docs/settings-keys.md). Clearing learned words calls the keyboard's
// ClearLearned on org.wildos.Keyboard.
Page {
    id: page
    title: qsTr("Keyboard")

    IniFile { id: conf; name: "keyboard" }
    function on(key) { return conf.revision >= 0 && conf.boolValue(key, true) }

    readonly property var layouts: [
        { value: "", label: qsTr("Follow the phone's language") },
        { value: "en", label: "English (QWERTY)" }, { value: "de", label: "Deutsch (QWERTZ)" },
        { value: "fr", label: "Français (AZERTY)" }, { value: "es", label: "Español" },
        { value: "it", label: "Italiano" }, { value: "pt", label: "Português" }
    ]
    readonly property string layout: conf.revision >= 0 ? String(conf.value("layout", "")) : ""
    property bool cleared: false
    property bool confirmClear: false

    Gap { size: 16 }

    Group {
        GlyphRow {
            glyph: "translate"
            title: qsTr("Layout")
            subtitle: (page.layouts.find(l => l.value === page.layout) || page.layouts[0]).label
            onClicked: {
                const p = page.pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), { title: qsTr("Layout"), options: page.layouts, current: page.layout })
                p.picked.connect(v => v.length > 0 ? conf.setValue("layout", v) : conf.remove("layout"))
            }
        }
    }

    Heading { text: qsTr("Typing help") }

    Group {
        SwitchRow { glyph: "check"; icon: "check"; title: qsTr("Autocorrect"); subtitle: qsTr("Space and punctuation fix a typo"); checked: page.on("autocorrect"); onToggled: (v) => conf.setValue("autocorrect", v) }
        SwitchRow { glyph: "text"; icon: "text"; title: qsTr("Capital letters"); subtitle: qsTr("At the start of each sentence"); checked: page.on("autoCapitalise"); onToggled: (v) => conf.setValue("autoCapitalise", v) }
        SwitchRow { glyph: "sparkle"; title: qsTr("Suggestions"); subtitle: qsTr("The row of words above the keys"); checked: page.on("predictions"); onToggled: (v) => conf.setValue("predictions", v) }
        SwitchRow { glyph: "history"; title: qsTr("Learn new words"); subtitle: qsTr("Never in password fields. Stays on this phone."); checked: page.on("learning"); onToggled: (v) => conf.setValue("learning", v) }
        SwitchRow { glyph: "keyboard"; title: qsTr("Double space for full stop"); checked: page.on("doubleSpaceFullStop"); onToggled: (v) => conf.setValue("doubleSpaceFullStop", v) }
        SwitchRow { icon: "vibrate"; title: qsTr("Vibrate on keypress"); checked: page.on("haptics"); onToggled: (v) => conf.setValue("haptics", v) }
    }

    Gap { size: 12 }

    Group {
        GlyphRow {
            icon: "trash"
            title: page.cleared ? qsTr("Learned words cleared") : qsTr("Clear learned words")
            subtitle: qsTr("Forget every word the keyboard has learned from you")
            chevron: false
            onClicked: page.confirmClear = true
        }
    }

    overlay: [
        ConfirmSheet {
            open: page.confirmClear
            title: qsTr("Clear learned words?")
            body: qsTr("The keyboard forgets names and words it learned from your typing.")
            confirmText: qsTr("Clear")
            onConfirmed: {
                page.confirmClear = false
                Sys.start("gdbus", ["call", "--session", "--dest", "org.wildos.Keyboard", "--object-path", "/org/wildos/Keyboard",
                                    "--method", "org.wildos.Keyboard.ClearLearned"], r => {
                    // Keyboard not running: its file is the whole store.
                    if (r.code !== 0) Sys.writeFile(Sys.dataDir() + "/wildos/keyboard/learned.tsv", "", true)
                    page.cleared = true
                })
            }
            onCancelled: page.confirmClear = false
        }
    ]
}
