import QtQuick
import Wild.Ui

// A group's heading on the Sessions and Settings boards: 14 points, 600,
// 60 percent white, 18 above and 8 below.
Item {
    property alias text: label.text
    anchors.left: parent ? parent.left : undefined
    anchors.leftMargin: Theme.u(Theme.pageMargin + 6)
    width: label.width
    height: Theme.u(18 + 8) + label.height
    Label {
        id: label
        y: Theme.u(18)
        size: 14
        weight: 600
        color: TermColours.soft(0.6)
        Accessible.role: Accessible.Heading
    }
}
