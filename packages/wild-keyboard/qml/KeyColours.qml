pragma Singleton
import QtQuick
import Wild.Ui

// The keyboard's own greys, from the Conversation board for dark. Light
// follows Gboard's light keys: white letters on a pale grey panel, the
// function keys a step darker, so the two kinds still read apart.
QtObject {
    readonly property bool dark: Theme.dark
    readonly property color panel: dark ? "#141618" : "#e3e5e9"
    readonly property color letter: dark ? "#2a2c2f" : "#ffffff"
    readonly property color letterPressed: dark ? "#3a3c40" : "#d3d6dc"
    readonly property color fn: dark ? "#3a3c40" : "#c5c9d0"
    readonly property color fnPressed: dark ? "#2a2c2f" : "#b3b8c0"
    readonly property color shadow: dark ? "#0b0c0f" : "#a9aeb6"
    // Shift while it is on: the one key that inverts.
    readonly property color shiftOn: dark ? "#ffffff" : "#2a2c2f"
    readonly property color shiftOnInk: dark ? "#141618" : "#ffffff"
    // Pills and rows in the tools bar, clipboard and settings panels.
    readonly property color chip: dark ? "#1f2124" : "#f4f5f7"
    readonly property color chipPressed: dark ? "#2a2c2f" : "#d3d6dc"
    readonly property color row: dark ? "#1d1f21" : "#ffffff"
    // Hairlines between rows and under the tools bar.
    readonly property color line: dark ? "#1d1f21" : "#cfd2d8"
}
