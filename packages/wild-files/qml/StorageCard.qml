import QtQuick
import Wild.Ui
import WildFiles.Backend

// How full the phone is, drawn as Settings' Storage page draws it: what is
// used in large type, the bar, and what is free under it.
Rectangle {
    id: card
    property real total: 0
    property real free: 0
    readonly property real used: Math.max(0, total - free)

    height: col.height + 2 * Theme.u(20)
    radius: Theme.u(Theme.radiusCard)
    color: Theme.card
    visible: total > 0
    Accessible.role: Accessible.StaticText
    Accessible.name: qsTr("%1 used of %2, %3 free").arg(Files.sizeText(used)).arg(Files.sizeText(total)).arg(Files.sizeText(free))

    Column {
        id: col
        x: Theme.u(20)
        y: Theme.u(20)
        width: parent.width - 2 * x
        spacing: Theme.u(12)
        Row {
            spacing: Theme.u(8)
            Label {
                id: usedLabel
                text: Files.sizeText(card.used)
                size: 28
                weight: 600
                tracking: -0.02
            }
            Label {
                anchors.baseline: usedLabel.baseline
                text: qsTr("used of %1").arg(Files.sizeText(card.total))
                size: 15
                color: Theme.textSecondary
            }
        }
        Rectangle {
            id: bar
            width: parent.width
            height: Theme.u(12)
            radius: Theme.u(6)
            color: Theme.switchOff
            AccentFill {
                height: parent.height
                width: card.total > 0 ? Math.max(height, parent.width * card.used / card.total) : 0
                radius: parent.radius
            }
        }
        Label {
            text: qsTr("%1 free").arg(Files.sizeText(card.free))
            size: 15
            color: Theme.textSecondary
        }
    }
}
