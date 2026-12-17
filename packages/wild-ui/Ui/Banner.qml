import QtQuick

// The status card at the top of a page ("Your phone is protected"):
// radius 14, 16 points of padding, a 44 point mark, an 18 point title and
// a 14 point body.
//   tone "protected"  blue shield with a tick
//        "attention"  amber warning icon, for something the user should fix
//        "info"       neutral info icon
Rectangle {
    id: banner
    property string title
    property string body
    property string tone: "protected"
    property bool interactive: false
    signal clicked()

    implicitHeight: Math.max(Theme.u(44), textColumn.implicitHeight) + 2 * Theme.u(16)
    height: implicitHeight
    radius: Theme.u(Theme.radiusBanner)
    color: Theme.card

    Item {
        id: markBox
        x: Theme.u(16)
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.u(44)
        height: width
        ShieldMark {
            anchors.fill: parent
            visible: banner.tone === "protected"
            size: 44
        }
        Icon {
            anchors.centerIn: parent
            visible: banner.tone !== "protected"
            name: banner.tone === "attention" ? "warning" : "info"
            size: 34
            color: banner.tone === "attention" ? Theme.privacyOn : Theme.shield
        }
    }

    Column {
        id: textColumn
        anchors.left: markBox.right
        anchors.leftMargin: Theme.u(14)
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(16)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(3)
        Label {
            width: parent.width
            text: banner.title
            size: Theme.typeCardTitle
            weight: 600
            wrapMode: Text.WordWrap
        }
        Label {
            width: parent.width
            visible: banner.body.length > 0
            text: banner.body
            size: Theme.typeSecondary
            lineHeightMode: Text.FixedHeight
            lineHeight: Theme.fs(19)
            color: Theme.textCardBody
            wrapMode: Text.WordWrap
        }
    }

    Pressable {
        anchors.fill: parent
        radius: parent.radius
        visible: banner.interactive
        onClicked: banner.clicked()
    }
}
