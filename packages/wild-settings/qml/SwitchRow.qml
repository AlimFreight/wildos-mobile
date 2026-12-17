import QtQuick
import Wild.Ui

// A row with a switch. Bind checked to the real state; toggled(on) asks
// for the change.
GlyphRow {
    id: row
    property bool checked
    property bool busy: false
    signal toggled(bool on)
    chevron: false
    onClicked: if (enabled) row.toggled(!row.checked)
    Switch {
        checked: row.checked
        busy: row.busy
        enabled: row.enabled
        onToggled: (c) => row.toggled(c)
    }
}
