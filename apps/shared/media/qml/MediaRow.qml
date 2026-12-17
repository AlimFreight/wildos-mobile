import QtQuick
import Wild.Ui

// One item in a list: cover on the left (square, round for people and
// artists, or 16:9 for videos), a title and a line under it, and optional
// trailing items (a duration, a download mark, a "more" button). The rows
// follow the boards' list rows: 16 point title at 500, 14 point secondary
// line, 12 points between cover and text.
Item {
    id: row
    property string thumb
    property string title
    property string subtitle
    property string detail
    property bool round: false
    property bool wide: false
    property real coverSize: wide ? 148 : 56
    property bool current: false
    property string badge
    property bool dimmed: false
    // A track number in place of the cover, for album pages.
    property string leadingText
    // Side padding inside the row, for rows that fill a ListView's width
    // (a ListView places its delegates at x 0).
    property real inset: 0
    default property alias trailing: trailingRow.data
    signal clicked()
    signal pressAndHold()

    height: Theme.u(wide ? 83 + 16 : Math.max(coverSize, 40) + 16)
    opacity: dimmed ? 0.45 : 1
    Accessible.role: Accessible.Button
    Accessible.name: title + (subtitle ? ", " + subtitle : "")

    Pressable {
        anchors.fill: parent
        anchors.leftMargin: row.inset > 0 ? Theme.u(8) : -Theme.u(8)
        anchors.rightMargin: row.inset > 0 ? Theme.u(8) : -Theme.u(8)
        radius: Theme.u(14)
        onClicked: row.clicked()
        onPressAndHold: row.pressAndHold()
    }

    Label {
        visible: row.leadingText.length > 0
        x: row.inset
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.u(28)
        text: row.leadingText
        size: 15
        color: row.current ? Theme.accent : Theme.textSecondary
    }

    Cover {
        id: cover
        x: row.inset
        anchors.verticalCenter: parent.verticalCenter
        visible: row.leadingText.length === 0
        width: row.leadingText.length > 0 ? Theme.u(28) : Theme.u(row.coverSize)
        height: row.wide ? Theme.u(83) : Theme.u(row.coverSize)
        corner: Theme.u(row.wide ? 12 : 10)
        round: row.round
        source: row.thumb

        Rectangle {
            visible: row.badge.length > 0
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Theme.u(5)
            width: badgeLabel.implicitWidth + Theme.u(10)
            height: Theme.u(20)
            radius: Theme.u(6)
            color: Qt.rgba(0, 0, 0, 0.78)
            Label {
                id: badgeLabel
                anchors.centerIn: parent
                text: row.badge
                size: 12
                weight: 600
            }
        }
    }

    Column {
        anchors.left: cover.right
        anchors.leftMargin: Theme.u(12)
        anchors.right: trailingRow.left
        anchors.rightMargin: trailingRow.width > 0 ? Theme.u(8) : 0
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(2)
        Label {
            width: parent.width
            text: row.title
            size: row.wide ? 15 : 16
            weight: 500
            color: row.current ? Theme.accent : Theme.textPrimary
            maximumLineCount: row.wide ? 2 : 1
            wrapMode: row.wide ? Text.WordWrap : Text.NoWrap
            elide: Text.ElideRight
            lineHeight: Theme.u(row.wide ? 20 : 21)
            lineHeightMode: Text.FixedHeight
        }
        Label {
            width: parent.width
            visible: text.length > 0
            text: row.subtitle
            size: 14
            color: Theme.textSecondary
            elide: Text.ElideRight
        }
        Label {
            width: parent.width
            visible: text.length > 0
            text: row.detail
            size: 13
            color: Theme.textSecondary
            elide: Text.ElideRight
        }
    }

    Row {
        id: trailingRow
        anchors.right: parent.right
        anchors.rightMargin: row.inset
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(4)
    }
}
