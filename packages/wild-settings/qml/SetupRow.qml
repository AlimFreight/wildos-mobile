import QtQuick
import Wild.Ui
import WildSettings.Backend

// A row of a setup list: #1a1d23, 4 corners inside the group and 16 at
// the group's own ends, 3 apart. Glyph, title, a line under it, and
// whatever goes on the right (a switch, a tick).
Rectangle {
    id: row
    property bool first: false
    property bool last: false
    property string iconPaths: ""
    // A glyph of its own instead (the Wi-Fi fan), and its size and gap.
    property string glyphSource: ""
    property real glyphWidth: 24
    property real glyphHeight: 24
    property real glyphGap: 16
    property string title
    property string subtitle
    property color subtitleColor: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.62)
    property real minHeight: 66
    property real titleSize: 17
    property bool tappable: true
    default property alias trailing: right.data
    signal clicked()

    width: parent ? parent.width : 0
    height: Math.max(Theme.u(minHeight), body.implicitHeight + Theme.u(20))
    color: "#1a1d23"
    topLeftRadius: first ? Theme.u(16) : Theme.u(4)
    topRightRadius: topLeftRadius
    bottomLeftRadius: last ? Theme.u(16) : Theme.u(4)
    bottomRightRadius: bottomLeftRadius
    Accessible.role: Accessible.Button
    Accessible.name: title

    Item {
        id: glyph
        visible: row.iconPaths !== "" || row.glyphSource !== ""
        x: Theme.u(18)
        width: visible ? Theme.u(row.glyphWidth) : 0
        height: parent.height
        SetupIcon { visible: row.iconPaths !== ""; anchors.centerIn: parent; paths: row.iconPaths; size: 22 }
        Image {
            visible: row.glyphSource !== ""
            anchors.centerIn: parent
            width: Theme.u(row.glyphWidth)
            height: Theme.u(row.glyphHeight)
            sourceSize: Qt.size(width * 2, height * 2)
            source: row.glyphSource
        }
    }
    Column {
        id: body
        anchors.left: glyph.visible ? glyph.right : parent.left
        anchors.leftMargin: glyph.visible ? Theme.u(row.glyphGap) : Theme.u(18)
        anchors.right: right.left
        anchors.rightMargin: right.width > 0 ? Theme.u(16) : 0
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(2)
        Text {
            width: parent.width
            text: row.title
            color: "#ffffff"
            elide: Text.ElideRight
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(row.titleSize)
            font.weight: Theme.weight(480)
        }
        Text {
            visible: text !== ""
            width: parent.width
            text: row.subtitle
            color: row.subtitleColor
            wrapMode: Text.WordWrap
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(14)
        }
    }
    Row {
        id: right
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(18)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(12)
    }
    Rectangle {
        anchors.fill: parent
        topLeftRadius: row.topLeftRadius
        topRightRadius: row.topRightRadius
        bottomLeftRadius: row.bottomLeftRadius
        bottomRightRadius: row.bottomRightRadius
        color: "#ffffff"
        opacity: press.pressed ? 0.06 : 0
        MouseArea { id: press; anchors.fill: parent; enabled: row.tappable; onClicked: { Fingerprint.haptic("toggle"); row.clicked() } }
    }
}
