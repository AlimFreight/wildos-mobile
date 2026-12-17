import QtQuick
import Wild.Ui

// A bottom tab: 24 point line icon over a 12 point label, white when
// current, 55% white otherwise.
Item {
    id: tab
    property string text
    property string path
    property bool current: false
    signal clicked()

    height: Theme.u(58)
    opacity: enabled ? 1 : 0.4
    Accessible.role: Accessible.PageTab
    Accessible.name: text
    Accessible.selected: current

    readonly property color tint: current ? Theme.textPrimary : Qt.rgba(1, 1, 1, 0.55)

    Column {
        anchors.centerIn: parent
        spacing: Theme.u(4)
        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            path: tab.path
            size: 24
            color: tab.tint
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: tab.text
            size: 12
            weight: 600
            color: tab.tint
        }
    }

    Pressable {
        anchors.fill: parent
        feedback: false
        onClicked: tab.clicked()
    }
}
