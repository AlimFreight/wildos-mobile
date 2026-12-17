import QtQuick
import Wild.Ui
import WildStore

// One of the three trust tiles on an app page: radius 22, #17181b with a
// #252729 border, 12 by 10 padding, a 24 point icon, a 13 point title and a
// 12 point line under it. A mark the app has not earned stays in place,
// greyed, saying so, so the three always read the same way.
Rectangle {
    id: tile
    property string iconPath
    property bool shield: false
    property bool earned: true
    property string title
    property string body

    implicitHeight: column.implicitHeight + 2 * Theme.u(12)
    radius: Theme.u(22)
    color: Theme.card
    Accessible.role: Accessible.StaticText
    Accessible.name: title + ". " + body

    Column {
        id: column
        x: Theme.u(10)
        y: Theme.u(12)
        width: parent.width - 2 * x
        spacing: Theme.u(6)
        opacity: tile.earned ? 1 : 0.55

        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Theme.u(24)
            height: width
            ShieldMark {
                anchors.fill: parent
                visible: tile.shield
                size: 24
                color: tile.earned ? Theme.shield : Theme.textSecondary
            }
            Icon {
                anchors.fill: parent
                visible: !tile.shield
                path: tile.iconPath
                size: 24
                color: tile.earned ? Theme.textTrust : Theme.textSecondary
            }
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: tile.title
            size: 13
            weight: 600
            lineHeightMode: Text.FixedHeight
            lineHeight: Theme.fs(16.25)
            wrapMode: Text.WordWrap
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: tile.body
            size: 12
            lineHeightMode: Text.FixedHeight
            lineHeight: Theme.fs(15.6)
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
        }
    }
}
