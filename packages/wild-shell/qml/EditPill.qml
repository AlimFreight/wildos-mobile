import QtQuick
import WildShell

// The 40pt dark pill buttons along the top of edit mode (EditHome board):
// glyph and label, #17181b with a #2f3033 rim.
Rectangle {
    id: pill
    property string text
    property string glyph
    property real glyphStroke: 2
    signal clicked()

    width: row.implicitWidth + Theme.u(32)
    height: Theme.u(40)
    radius: Theme.radiusTile
    color: tap.pressed ? Qt.rgba(1, 1, 1, 0.14) : Theme.wallControlFill

    Row {
        id: row
        anchors.centerIn: parent
        spacing: Theme.u(6)
        Glyph {
            color: Theme.wallText
            anchors.verticalCenter: parent.verticalCenter
            size: Theme.u(18)
            path: pill.glyph
            strokeWidth: pill.glyphStroke
            visible: pill.glyph !== ""
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: pill.text
            color: Theme.wallText
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(15)
            font.weight: Theme.weight(Font.DemiBold)
        }
    }
    MouseArea {
        id: tap
        anchors.fill: parent
        onClicked: pill.clicked()
    }
}
