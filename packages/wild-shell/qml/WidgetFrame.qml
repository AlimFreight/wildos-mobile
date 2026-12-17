import QtQuick
import WildShell
import WildShell.Backend

// Holds a home widget. In edit mode it wiggles with the apps and carries a
// remove badge on its top-left corner (EditHome board).
Item {
    id: frame
    property bool editing: false
    property int wiggleIndex: 0
    default property alias content: holder.data
    signal remove()

    Item {
        id: holder
        anchors.fill: parent
        transformOrigin: Item.Center
        SequentialAnimation on rotation {
            running: frame.editing && frame.visible && !Theme.reducedMotion && Power.screenOn
            loops: Animation.Infinite
            // A wide widget turns less than an icon for the same edge travel.
            NumberAnimation { from: -0.6; to: 0.6; duration: frame.wiggleIndex % 2 ? 340 : 320; easing.type: Easing.InOutQuad }
            NumberAnimation { from: 0.6; to: -0.6; duration: frame.wiggleIndex % 2 ? 340 : 320; easing.type: Easing.InOutQuad }
            onRunningChanged: if (!running) holder.rotation = 0
        }
    }

    RemoveBadge {
        visible: frame.editing
        x: -Theme.u(6) + Theme.u(13) - centre
        y: -Theme.u(6) + Theme.u(13) - centre
        onTapped: frame.remove()
    }
}
