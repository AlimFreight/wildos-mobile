import QtQuick
import Wild.Ui

// The setup boards' bottom sheet: the screen dims to 60% black, the sheet
// (#121418, 24 corners on top) rises 40 and fades in on the soft spring,
// with a grabber, a title and its content 14 apart. A tap on the dim
// closes it.
Item {
    id: sheet
    property bool open: false
    property string title
    property string body
    // The Accessibility sheet's line: smaller, fainter and 8 closer under
    // the title.
    property bool bodySmall: false
    readonly property real bodyGap: bodySmall ? -8 : 0
    default property alias content: col.data
    signal dismissed()

    anchors.fill: parent
    z: 20
    visible: dim.opacity > 0.01

    Spring {
        id: rise
        token: Theme.springSoft
        precision: 0.001
        to: sheet.open ? 1 : 0
    }
    readonly property real shown: Theme.reducedMotion ? (open ? 1 : 0) : Math.max(0, Math.min(1, rise.value))

    Rectangle {
        id: dim
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.6)
        opacity: sheet.shown
        MouseArea { anchors.fill: parent; enabled: sheet.open; onClicked: sheet.dismissed() }
    }
    Rectangle {
        id: card
        anchors.left: parent.left
        anchors.right: parent.right
        y: parent.height - height + Theme.u(40) * (1 - sheet.shown)
        opacity: sheet.shown
        height: Math.min(col.implicitHeight + Theme.u(10) + Theme.u(34) + Theme.bottomInset, Theme.u(720))
        color: "#121418"
        topLeftRadius: Theme.u(24)
        topRightRadius: Theme.u(24)
        Accessible.role: Accessible.Dialog
        Accessible.name: sheet.title
        MouseArea { anchors.fill: parent }
        Flickable {
            anchors.fill: parent
            anchors.topMargin: Theme.u(10)
            anchors.leftMargin: Theme.u(16)
            anchors.rightMargin: Theme.u(16)
            anchors.bottomMargin: Theme.u(34) + Theme.bottomInset
            contentHeight: col.implicitHeight
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Column {
                id: col
                width: parent.width
                spacing: Theme.u(14)
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Theme.u(36)
                    height: Theme.u(4)
                    radius: Theme.u(2)
                    color: Qt.rgba(1, 1, 1, 0.25)
                }
                Text {
                    width: parent.width
                    leftPadding: Theme.u(4)
                    rightPadding: Theme.u(4)
                    text: sheet.title
                    color: "#ffffff"
                    wrapMode: Text.WordWrap
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.fs(20)
                    font.weight: Theme.weight(550)
                }
                Item {
                    visible: sheet.body !== ""
                    width: parent.width
                    height: bodyText.height + Theme.u(sheet.bodyGap)
                    Text {
                        id: bodyText
                        y: Theme.u(sheet.bodyGap)
                        width: parent.width
                        leftPadding: Theme.u(4)
                        rightPadding: Theme.u(4)
                        text: sheet.body
                        color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, sheet.bodySmall ? 0.62 : 0.72)
                        wrapMode: Text.WordWrap
                        lineHeight: sheet.bodySmall ? 1 : Theme.fs(23)
                        lineHeightMode: sheet.bodySmall ? Text.ProportionalHeight : Text.FixedHeight
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.fs(sheet.bodySmall ? 15 : 16)
                    }
                }
            }
        }
    }
}
