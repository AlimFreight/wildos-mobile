pragma Singleton
import QtQuick

// Line icons the Store boards draw that Wild.Ui's Icons does not have, as
// SVG path data on a 24 unit grid, copied from Store.dc.html and
// StoreApp.dc.html.
QtObject {
    readonly property string phone: "M8.5 2h7a2.5 2.5 0 0 1 2.5 2.5v15a2.5 2.5 0 0 1 -2.5 2.5h-7a2.5 2.5 0 0 1 -2.5 -2.5v-15a2.5 2.5 0 0 1 2.5 -2.5zM11 18h2"
    readonly property string code: "M8 7l-5 5 5 5M16 7l5 5-5 5"
    readonly property string globe: "M12 3a9 9 0 1 1 0 18a9 9 0 1 1 0 -18zM3 12h18M12 3a14 14 0 0 1 0 18M12 3a14 14 0 0 0 0 18"
    readonly property string folder: "M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"
    readonly property string bluetooth: "M7 7l10 10-5 5V2l5 5L7 17"
    readonly property string update: "M21 12a9 9 0 1 1-3-6.7L21 8M21 3v5h-5"

    // Permission keys from the backend to icon paths.
    function permission(key) {
        switch (key) {
        case "network": return globe
        case "files": return folder
        case "bluetooth": return bluetooth
        default: return ""
        }
    }
}
