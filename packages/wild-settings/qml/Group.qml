import QtQuick
import Wild.Ui

// A card of rows at the page's 16 point side margins.
ListGroup {
    anchors.left: parent ? parent.left : undefined
    anchors.right: parent ? parent.right : undefined
    anchors.leftMargin: Theme.u(16)
    anchors.rightMargin: Theme.u(16)
}
