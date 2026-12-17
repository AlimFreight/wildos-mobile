pragma Singleton
import QtQuick

// Sizes the way the Store shows them: always in MB, with enough decimals
// that a small app does not read as nothing (0.08 MB, 4.2 MB, 120 MB).
QtObject {
    function size(bytes) {
        if (!bytes || bytes <= 0) return ""
        const mb = bytes / 1e6
        const text = mb < 0.01 ? "0.01" : mb < 1 ? mb.toFixed(2) : mb < 10 ? mb.toFixed(1) : Math.round(mb).toString()
        return qsTr("%1 MB").arg(text)
    }
}
