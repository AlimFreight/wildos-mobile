import QtQuick
import Wild.Ui

// A row in a Store settings card, as the Store Settings board draws it: a
// 32 point tile (#24272d, radius 10) with an 18 point line icon, the 16
// point title, then the value in 15 point grey and a chevron. At least 54
// high, 14 in from the card's sides, a hairline under every row but the
// last that starts where the title does.
Item {
    id: row
    property string title
    property string value
    property string iconPath
    property bool last: false
    // "Add source" has no value and a fainter, larger chevron.
    property bool addRow: false
    signal clicked()

    implicitHeight: Theme.u(54)
    height: implicitHeight
    Accessible.role: Accessible.Button
    Accessible.name: value.length > 0 ? title + ", " + value : title

    Pressable {
        anchors.fill: parent
        onClicked: row.clicked()
    }

    Rectangle {
        id: tile
        x: Theme.u(14)
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.u(32)
        height: width
        radius: Theme.u(10)
        color: "#24272d"
        Icon {
            anchors.centerIn: parent
            path: row.iconPath
            size: 18
            strokeWidth: 2
        }
    }

    Item {
        anchors.left: tile.right
        anchors.leftMargin: Theme.u(12)
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(14)
        height: parent.height

        Label {
            anchors.left: parent.left
            anchors.right: trailing.left
            anchors.rightMargin: Theme.u(10)
            anchors.verticalCenter: parent.verticalCenter
            text: row.title
            size: 16
            elide: Text.ElideRight
        }
        Row {
            id: trailing
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(6)
            Label {
                anchors.verticalCenter: parent.verticalCenter
                visible: row.value.length > 0
                text: row.value
                size: 15
                color: Theme.textSecondary
            }
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "chevron"
                size: row.addRow ? 18 : 16
                strokeWidth: 1.8
                color: row.addRow ? Theme.textPrimary : Theme.textSecondary
                opacity: row.addRow ? 0.45 : 0.7
            }
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width + Theme.u(14)
            height: 1
            visible: !row.last
            color: Qt.rgba(1, 1, 1, 0.07)
        }
    }
}
