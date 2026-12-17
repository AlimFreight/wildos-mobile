pragma Singleton
import QtQuick
import Wild.Ui

// Terminal's own colours. The boards draw dark only; light takes the
// keyboard's light keys and the system's light surfaces.
//
// Two sets: the keys, suggestion bar and sheets follow the phone's Light or
// Dark, while the tabs and status strip sit on the terminal screen and so
// follow its colour scheme, which can stay dark on a light phone.
QtObject {
    // "wild" matches the phone; the others are fixed.
    readonly property string scheme: Prefs.theme === "wild" ? (Theme.dark ? "wilddark" : "wildlight")
                                                             : Prefs.theme === "wilddark" || Prefs.theme === "wildlight"
                                                               || Prefs.theme === "classic" ? Prefs.theme : "wilddark"
    readonly property bool screenDark: scheme !== "wildlight"

    // The screen, for the settings preview; terminalview.cpp holds the
    // full palettes.
    readonly property color screenBg: scheme === "classic" ? "#000000" : screenDark ? "#0d0f15" : "#f6f7f9"
    readonly property color screenInk: scheme === "classic" ? "#e5e5e5" : screenDark ? "#d7deef" : "#1f232b"
    readonly property color screenGreen: scheme === "classic" ? "#00cd00" : screenDark ? "#5fd39a" : "#1e8a5a"
    readonly property color screenDim: scheme === "classic" ? "#7f7f7f" : screenDark ? "#757a85" : "#8a8f99"
    readonly property color screenBlue: scheme === "classic" ? "#5c5cff" : screenDark ? "#8fb4ff" : "#3a62c8"

    // On the screen: tabs, square buttons, the status strip.
    readonly property color barTile: screenDark ? "#1a1d23" : "#e4e7ec"
    readonly property color barRaised: screenDark ? "#1f2228" : "#e4e7ec"
    readonly property color barInk: screenDark ? "#ffffff" : "#1f232b"
    function barSoft(a) { return screenDark ? Qt.rgba(232 / 255, 236 / 255, 248 / 255, a) : Qt.rgba(31 / 255, 35 / 255, 43 / 255, a + 0.1) }
    readonly property color barHairline: screenDark ? Qt.rgba(1, 1, 1, 0.06) : Qt.rgba(0, 0, 0, 0.08)
    readonly property color ended: screenDark ? Qt.rgba(1, 1, 1, 0.3) : Qt.rgba(0, 0, 0, 0.3)
    readonly property color flash: screenDark ? "#ffffff" : "#000000"
    readonly property color ssh: screenDark ? "#5fd39a" : "#1e8a5a"

    // The keys and bars under the screen, after the phone.
    readonly property bool dark: Theme.dark
    readonly property color panel: dark ? "#121418" : "#e3e5e9"
    readonly property color keyboard: dark ? "#16181d" : "#e3e5e9"
    readonly property color chip: dark ? "#1f2228" : "#ffffff"
    readonly property color chipInk: dark ? "#e8ecf6" : "#1f232b"
    readonly property color tile: dark ? "#1a1d23" : "#ffffff"
    readonly property color key: dark ? "#2a2e36" : "#ffffff"
    readonly property color fn: dark ? "#3a3f49" : "#c5c9d0"
    readonly property color popup: dark ? "#3a3f49" : "#f4f5f7"
    readonly property color ink: dark ? "#ffffff" : "#1f232b"
    readonly property color shiftOn: dark ? "#ffffff" : "#2a2c2f"
    readonly property color shiftOnInk: dark ? "#141618" : "#ffffff"
    function soft(a) { return dark ? Qt.rgba(232 / 255, 236 / 255, 248 / 255, a) : Qt.rgba(31 / 255, 35 / 255, 43 / 255, a + 0.1) }
    function pressed(c) { return dark ? Qt.lighter(c, 1.35) : Qt.darker(c, 1.12) }
    readonly property color green: dark ? "#5fd39a" : "#1e8a5a"
    readonly property color sentInk: dark ? "#bff0d6" : "#17704a"
}
