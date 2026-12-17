import QtQuick
import WildShell
import WildShell.Backend

// A group of apps in All apps (Apps board, "Tools"): a 60pt #232527 tile
// with a 1px rim and up to four 22pt icons, labelled like an app.
Item {
    id: group
    property var apps: []
    property string name: "Tools"
    signal opened()

    height: Theme.u(6 + 60 + 8) + label.implicitHeight + Theme.u(6)

    Rectangle {
        id: tile
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.u(6)
        width: Theme.u(60)
        height: width
        radius: Theme.radiusTile
        color: Theme.folder
        scale: tap.pressed ? 0.94 : 1
        Behavior on scale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }

        Grid {
            anchors.fill: parent
            anchors.margins: Theme.u(5)
            columns: 2
            spacing: Theme.u(2)
            Repeater {
                model: group.apps.slice(0, 4)
                Item {
                    required property string modelData
                    width: (tile.width - Theme.u(12)) / 2
                    height: width
                    AppIcon {
                        anchors.centerIn: parent
                        size: Theme.u(22)
                        shadow: false
                        source: Apps.icon(parent.modelData)
                    }
                }
            }
        }
    }

    Text {
        id: label
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: tile.bottom
        anchors.topMargin: Theme.u(8)
        text: group.name
        color: Theme.textPrimary
        font.family: Theme.fontUi
        font.pixelSize: Theme.u(14)
        font.weight: Theme.weight(Font.Medium)
        style: Theme.dark ? Text.Raised : Text.Normal
        styleColor: Qt.rgba(0, 0, 0, 0.35)
    }

    MouseArea {
        id: tap
        anchors.fill: parent
        onClicked: group.opened()
    }
    Accessible.role: Accessible.Button
    Accessible.name: group.name + " group, " + group.apps.length + " apps"
}
