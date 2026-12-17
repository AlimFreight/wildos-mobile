import QtQuick
import Wild.Ui

// The row over the extra keys: the two commands from this session's
// history that best fit what is typed, with how often each was run, and
// the Snippets button.
Rectangle {
    id: bar
    property var items: []
    signal picked(string command)
    signal snippets()

    color: TermColours.panel
    implicitHeight: Theme.u(40)
    clip: true

    Row {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(8)
        anchors.right: snippetButton.left
        anchors.rightMargin: Theme.u(6)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(6)
        Repeater {
            model: bar.items
            Rectangle {
                id: chip
                required property var modelData
                height: Theme.u(30)
                width: Math.min(Theme.u(260), row.implicitWidth + Theme.u(20))
                radius: Theme.u(8)
                color: TermColours.chip
                clip: true
                Row {
                    id: row
                    x: Theme.u(10)
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.u(8)
                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, Theme.u(260) - Theme.u(20) - count.implicitWidth - Theme.u(8))
                        text: chip.modelData.command
                        size: 12
                        font.family: Prefs.mono
                        color: TermColours.chipInk
                        elide: Text.ElideRight
                    }
                    Label {
                        id: count
                        anchors.verticalCenter: parent.verticalCenter
                        text: chip.modelData.count + "×"
                        size: 11
                        color: TermColours.soft(0.45)
                    }
                }
                Pressable {
                    anchors.fill: parent
                    radius: parent.radius
                    onClicked: bar.picked(chip.modelData.command)
                }
            }
        }
    }

    Rectangle {
        id: snippetButton
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(8)
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.u(34)
        height: Theme.u(30)
        radius: Theme.u(8)
        color: TermColours.chip
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Snippets")
        Icon {
            anchors.centerIn: parent
            path: "M13 3 5 13.5h6l-1 7.5 8-10.5h-6z"
            size: 18
            strokeWidth: 1.8
        }
        Pressable {
            anchors.fill: parent
            radius: parent.radius
            scaleTarget: snippetButton
            onClicked: bar.snippets()
        }
    }
}
