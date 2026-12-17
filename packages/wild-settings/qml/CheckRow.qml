import QtQuick
import Wild.Ui

// A choice in a list, with the accent tick when it is the current one.
GlyphRow {
    id: choice
    property bool selected
    chevron: false
    Icon {
        visible: choice.selected
        name: "check"
        size: 22
        color: Theme.accent
    }
}
