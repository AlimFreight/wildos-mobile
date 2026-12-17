import QtQuick
import WildShell

// The round "minus" badge on icons and widgets in edit mode (EditHome
// board): 24 to 26pt, #3a3c40 with a dark rim. The touch area is 44pt and
// reaches up and left from the badge, away from the icon it sits on, so a
// drag that starts on the icon still moves the icon. Place it by `centre`.
Item {
    id: badge
    property real size: Theme.u(26)
    readonly property real centre: Theme.u(30)
    signal tapped()

    width: Theme.u(44)
    height: Theme.u(44)

    Rectangle {
        x: badge.centre - width / 2
        y: badge.centre - height / 2
        width: badge.size
        height: width
        radius: width / 2
        color: "#3a3c40"
        border.color: Theme.wallSurface0
        border.width: Theme.u(1.5)
        Rectangle {
            anchors.centerIn: parent
            width: Theme.u(10)
            height: Theme.u(2)
            radius: Theme.u(1)
            color: Theme.wallText
        }
    }
    MouseArea { anchors.fill: parent; onClicked: badge.tapped() }
}
