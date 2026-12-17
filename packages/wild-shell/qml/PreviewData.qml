import QtQuick
import WildShell.Backend

// The design boards' sample content, shown only when Style.preview is on
// (WILD_SHELL_PREVIEW=1 or ~/.config/wildos/shell-preview), to compare the
// shell with the boards. Nothing here is presented as real otherwise.
QtObject {
    readonly property bool on: Style.preview

    readonly property var weather: on ? {
        temp: "9°", line: "9° and clearing.", summary: "Clearing by 11:00", range: "High 12°, low 5°"
    } : null
    readonly property string nextEvent: on ? "Team catch-up at 10:15." : ""
    readonly property var favourites: on ? [
        { initial: "S", name: "Sam", from: "#ffb37a", to: "#ff5f8a" },
        { initial: "A", name: "Ana", from: "#7cb8ff", to: "#5f2fd0" },
        { initial: "J", name: "Jo", from: "#86ecd9", to: "#12968a" }
    ] : []
    readonly property var media: on ? {
        title: "Morning Mix", where: "Playing on speaker", progress: 0.38, playing: true
    } : null
    readonly property var timer: on ? { name: "Pasta timer", left: "06:12", progress: 58 / 82 } : null
    readonly property int notifications: on ? 4 : 0
}
