import QtQuick
import Wild.Ui
import WildStore

// One row of the Android apps section, in AppRow's measures: 54 point
// icon, 17 point name, 14 point line, the button, at least 76 high.
// dimmed greys the row while it cannot be got yet.
Item {
    id: row
    property string name
    property string icon
    property string line
    property string error
    property bool dimmed: false
    property bool buttonVisible: true
    property bool buttonEnabled: true
    property alias working: action.working
    property alias stoppable: action.stoppable
    property alias workText: action.workText
    property alias progress: action.progress
    property alias installed: action.installed
    property alias opens: action.opens
    signal tapped()
    signal getClicked()
    signal stopClicked()
    signal openClicked()

    height: Math.max(Theme.u(76), texts.implicitHeight + Theme.u(12))
    Accessible.role: Accessible.ListItem
    Accessible.name: name + ", " + line

    Pressable {
        anchors.fill: parent
        anchors.rightMargin: action.width + Theme.u(8)
        feedback: false
        onClicked: row.tapped()
    }

    AndroidIcon {
        id: art
        anchors.verticalCenter: parent.verticalCenter
        source: row.icon
        size: 54
        opacity: row.dimmed ? 0.45 : 1
    }

    Column {
        id: texts
        anchors.left: art.right
        anchors.leftMargin: Theme.u(14)
        anchors.right: action.left
        anchors.rightMargin: Theme.u(14)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(3)

        Label {
            width: parent.width
            text: row.name
            size: 17
            weight: 600
            color: row.dimmed ? Theme.textSecondary : Theme.textPrimary
            elide: Text.ElideRight
        }
        Label {
            width: parent.width
            text: row.line
            size: 14
            color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, row.dimmed ? 0.5 : 0.75)
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            visible: text.length > 0
        }
        Label {
            width: parent.width
            visible: row.error.length > 0
            text: row.error
            size: 12
            weight: 600
            color: Theme.textDestructive
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
    }

    AndroidButton {
        id: action
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        visible: row.buttonVisible
        enabled: row.buttonEnabled
        name: row.name
        onGetClicked: row.getClicked()
        onStopClicked: row.stopClicked()
        onOpenClicked: row.openClicked()
    }
}
