import QtQuick
import QtQuick.Effects

// A row in a ListGroup, drawn on the group's slab: leading icon, title,
// optional subtitle, and a value or a trailing control (put a Switch
// inside). A row that opens something (chevron: true) shows its value as a
// grey line under the title, with no chevron, as on the Settings board; a
// row that only reports something keeps its value on the right.
//
// iconStyle: "plain" or "circle"  a bare 22 point white line icon, stroke 1.8
//            "image"  a 40 point picture
//            "none"
Item {
    id: row
    property string title
    property string subtitle
    property string value
    property string icon
    // Path data on the 24 grid, for a line icon Icons does not have.
    property string iconPath
    property url iconSource
    // An image icon's size; 22 makes it a line icon in the 24 point slot.
    property real imageSize: 40
    property string iconStyle: iconSource.toString().length > 0 ? "image" : (icon.length > 0 || iconPath.length > 0 ? "circle" : "none")
    property color iconColor: Theme.textPrimary
    property bool chevron: true
    property real minHeight: Theme.rowMin
    property real verticalPadding: 6
    property real titleSize: Theme.typeRow
    property int titleWeight: 500
    property color titleColor: Theme.textPrimary
    // Kept for the rows that set them; the Settings board has no chevrons.
    property real chevronSize: 20
    property real chevronOpacity: 0.6
    property bool showDivider: false
    readonly property bool valueBelow: chevron && value.length > 0
    property bool interactive: true
    default property alias trailing: trailingRow.data
    signal clicked()

    width: parent ? parent.width : implicitWidth
    implicitHeight: Math.max(Theme.u(minHeight), body.implicitHeight + 2 * Theme.u(verticalPadding))
    height: implicitHeight
    opacity: enabled ? 1 : 0.4
    Accessible.role: Accessible.Button
    Accessible.name: title

    Pressable {
        anchors.fill: parent
        anchors.leftMargin: -Theme.u(18)
        anchors.rightMargin: -Theme.u(18)
        radius: Theme.u(4)
        enabled: row.interactive
        cursorShape: row.interactive ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: row.clicked()
    }

    Item {
        id: lead
        anchors.verticalCenter: parent.verticalCenter
        width: row.iconStyle === "none" ? 0 : row.iconStyle === "image" ? Theme.u(Math.max(24, row.imageSize)) : Theme.u(24)
        height: width
        visible: row.iconStyle !== "none"

        Icon {
            anchors.centerIn: parent
            visible: row.iconStyle === "circle" || row.iconStyle === "plain"
            name: row.icon
            path: row.iconPath.length > 0 ? row.iconPath : (row.icon.length > 0 && Icons[row.icon] !== undefined ? Icons[row.icon] : "")
            size: 22
            strokeWidth: 1.8
            color: row.iconColor
        }
        Image {
            anchors.centerIn: parent
            width: Theme.u(row.imageSize)
            height: width
            visible: row.iconStyle === "image"
            source: row.iconStyle === "image" ? row.iconSource : ""
            sourceSize.width: width * 2
            sourceSize.height: height * 2
            smooth: true
            asynchronous: true
            // Line icons (24 points or less) are drawn white for the dark
            // theme; on a light page they would vanish, so they take the
            // ink colour. Bigger images are pictures and keep their colours.
            layer.enabled: !Theme.dark && row.imageSize <= 24
            layer.effect: MultiEffect { brightness: -1 }
        }
    }

    Column {
        id: body
        anchors.left: lead.right
        anchors.leftMargin: row.iconStyle === "none" ? 0 : Theme.u(16)
        anchors.right: valueText.left
        anchors.rightMargin: valueText.visible ? Theme.u(12) : 0
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(2)
        Label {
            id: titleLabel
            width: parent.width
            text: row.title
            size: row.titleSize
            weight: row.titleWeight
            color: row.titleColor
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Label {
            width: parent.width
            visible: row.subtitle.length > 0
            text: row.subtitle
            size: Theme.typeSecondary
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        Label {
            width: parent.width
            visible: row.valueBelow
            text: row.value
            size: 14
            color: Theme.textTertiary
            elide: Text.ElideRight
        }
    }

    // The title's one-line width; implicitWidth of a wrapping Text follows
    // its wrapped layout, so it cannot say.
    TextMetrics {
        id: titleLine
        font: titleLabel.font
        text: row.title
    }

    Label {
        id: valueText
        anchors.right: trailingRow.left
        anchors.rightMargin: trailingRow.width > 0 ? Theme.u(12) : 0
        anchors.verticalCenter: parent.verticalCenter
        visible: row.value.length > 0 && !row.valueBelow
        // The title keeps its one line where it can: the value ("Ye Old
        // Wifi") gives way and elides first, down to 56 units.
        readonly property real room: trailingRow.x - (trailingRow.width > 0 ? Theme.u(12) : 0)
                                     - body.x - Theme.u(12) - Math.ceil(titleLine.advanceWidth) - 1
        width: visible ? Math.min(implicitWidth, Math.max(Theme.u(56), room)) : 0
        text: row.value
        size: Theme.typeValue
        color: Theme.textSecondary
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignRight
    }

    Row {
        id: trailingRow
        anchors.right: chev.left
        anchors.rightMargin: chev.visible && width > 0 ? Theme.u(12) : 0
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(8)
    }

    Icon {
        id: chev
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        visible: false
        width: 0
        name: "chevron"
        size: row.chevronSize
        opacity: row.chevronOpacity
    }
}
