import QtQuick
import Wild.Ui

// A section heading between cards: 20 points above, 4 below.
Item {
    property alias text: header.text
    width: parent ? parent.width : 0
    height: Theme.u(20) + header.height + Theme.u(4)
    SectionHeader {
        id: header
        x: Theme.u(22)
        y: Theme.u(20)
    }
}
