import QtQuick
import Wild.Ui

// Explanatory text under a card, at the headings' 22 point inset.
Label {
    property real gap: 10
    x: Theme.u(22)
    width: parent ? parent.width - 2 * x : 0
    topPadding: Theme.u(gap)
    size: 14
    color: Theme.textSecondary
    wrapMode: Text.WordWrap
}
