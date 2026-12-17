import QtQuick
import WildShell

// A row in the long-press menu (LongPress board): 50pt, 16pt text, a line
// glyph on the right, an optional avatar on the left and a 1px #252729
// divider above.
Item {
    id: row
    property string text
    property string glyph
    property real glyphStroke: 1.8
    property bool divider: false
    property bool danger: false
    property var avatar: null
    signal clicked()

    height: Theme.u(50)

    Rectangle {
        anchors.fill: parent
        color: Theme.surface2
        visible: tap.pressed
    }
    Rectangle {
        visible: row.divider
        width: parent.width
        height: 1
        color: Theme.borderSubtle
    }
    Row {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(16)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(12)
        Rectangle {
            visible: row.avatar !== null
            width: Theme.u(32)
            height: width
            radius: width / 2
            anchors.verticalCenter: parent.verticalCenter
            color: row.avatar ? row.avatar.from : "black"
            Text {
                anchors.centerIn: parent
                text: row.avatar ? row.avatar.initial : ""
                color: Theme.textPrimary
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(13)
                font.weight: Theme.weight(Font.Bold)
            }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: row.text
            color: row.danger ? Theme.textDestructive : Theme.textPrimary
            font.family: Theme.fontUi
            font.weight: Theme.weight(Font.Normal)
            font.pixelSize: Theme.u(16)
        }
    }
    Glyph {
        visible: row.glyph !== ""
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(16)
        anchors.verticalCenter: parent.verticalCenter
        size: Theme.u(20)
        path: row.glyph
        strokeWidth: row.glyphStroke
        color: row.danger ? Theme.textDestructive : Theme.textPrimary
        opacity: 0.9
    }
    MouseArea {
        id: tap
        anchors.fill: parent
        onClicked: row.clicked()
    }
}
