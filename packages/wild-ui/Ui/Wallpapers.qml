pragma Singleton
import QtQuick

// The built-in wallpapers (style.conf "wallpaper" ids) and the colours the
// design draws from each for "Colours from your wallpaper".
QtObject {
    readonly property var ids: ["ember", "silk", "nebula", "dusk", "copper", "amber", "lagoon", "iris", "meadow"]
    readonly property var names: ({ ember: qsTr("Ember"), silk: qsTr("Silk"), nebula: qsTr("Nebula"),
                                    dusk: qsTr("Dusk"), copper: qsTr("Copper"), amber: qsTr("Amber"),
                                    lagoon: qsTr("Lagoon"), iris: qsTr("Iris"), meadow: qsTr("Meadow") })
    readonly property var palettes: ({
        ember: ["#ffab8f", "#ff7a59", "#c58ee0", "#8faaff", "#e8e2dc"],
        silk: ["#d9c7ff", "#a98bff", "#ffc4d8", "#8fd3ff", "#ece8f4"],
        nebula: ["#b18cff", "#7b5cff", "#ff8ad8", "#5fd0ff", "#e6e0ff"],
        dusk: ["#ffb37a", "#ff6f8a", "#9c7bff", "#ffd98a", "#efe4dc"],
        copper: ["#e8a273", "#c9773e", "#ffd2a8", "#8fb4ff", "#efe6dd"],
        amber: ["#ffc46b", "#ff9a3d", "#ffe3a3", "#c58ee0", "#f1eadc"],
        lagoon: ["#8fd3e8", "#6fa8d8", "#f2b8c6", "#c4b2ff", "#e9eef2"],
        iris: ["#c4b2ff", "#8fd3c8", "#e0c8f0", "#8fb4ff", "#ece8f4"],
        meadow: ["#d8e07a", "#7fc4a0", "#f2a8c0", "#c4b2ff", "#ecefe2"]
    })
    // Shown while a picture loads, and in place of one that is not installed.
    readonly property var grounds: ({ ember: "#3a1f1a", silk: "#2a2436", nebula: "#1c1834",
                                      dusk: "#33202a", copper: "#30221a", amber: "#33280f",
                                      lagoon: "#0f2430", iris: "#15172a", meadow: "#10241a" })
    readonly property string dir: "/usr/share/backgrounds/wildos/"

    function isBuiltIn(id) { return ids.indexOf(id) >= 0 }
    function source(id) {
        if (!id || id.length === 0) return "file://" + dir + "ember.jpg"
        if (isBuiltIn(id)) return "file://" + dir + id + ".jpg"
        return id.startsWith("file:") ? id : "file://" + id
    }
    function palette(id) { return palettes[isBuiltIn(id) ? id : "ember"] }
}
