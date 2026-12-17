import QtQuick
import Wild.Ui

// A row on the Sessions and Settings boards, in a ListGroup's slab: a line
// icon, the title, a grey line under it (in the terminal face for
// addresses, shells and keys), and on the right a time, a session's mark
// or a control. Long press is for removing what the row stands for.
Item {
    id: row
    property string icon
    property string title
    property string subtitle
    property bool mono: false
    property string trailing
    property color mark: "transparent"
    property real minHeight: 64
    property bool interactive: true
    default property alias controls: controlRow.data
    signal clicked()
    signal held()

    width: parent ? parent.width : implicitWidth
    implicitHeight: Math.max(Theme.u(minHeight), body.implicitHeight + Theme.u(20))
    height: implicitHeight
    Accessible.role: Accessible.Button
    Accessible.name: title

    Pressable {
        anchors.fill: parent
        anchors.leftMargin: -Theme.u(18)
        anchors.rightMargin: -Theme.u(18)
        radius: Theme.u(4)
        enabled: row.interactive
        pressAndHoldInterval: 500
        onClicked: row.clicked()
        onPressAndHold: row.held()
    }

    Image {
        id: lead
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.u(24)
        height: width
        visible: row.icon.length > 0
        source: row.icon.length > 0 ? "../icons/" + row.icon + ".svg" : ""
        sourceSize.width: width * 2
        sourceSize.height: height * 2
        fillMode: Image.PreserveAspectFit
        smooth: true
    }

    Column {
        id: body
        anchors.left: lead.visible ? lead.right : parent.left
        anchors.leftMargin: lead.visible ? Theme.u(16) : 0
        anchors.right: right.left
        anchors.rightMargin: right.width > 0 ? Theme.u(12) : 0
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(2)
        Label {
            width: parent.width
            text: row.title
            size: 17
            weight: 500
            elide: Text.ElideRight
        }
        Label {
            width: parent.width
            visible: row.subtitle.length > 0
            text: row.subtitle
            size: row.mono ? 13 : 14
            font.family: row.mono ? Prefs.mono : Theme.fontUi
            color: TermColours.soft(0.62)
            elide: Text.ElideRight
        }
    }

    Row {
        id: right
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(12)
        Label {
            anchors.verticalCenter: parent.verticalCenter
            visible: row.trailing.length > 0
            text: row.trailing
            size: 12
            font.family: Prefs.mono
            color: TermColours.soft(0.55)
        }
        Item {
            anchors.verticalCenter: parent.verticalCenter
            visible: row.mark.a > 0
            width: Theme.u(12)
            height: width
            Diamond {
                anchors.centerIn: parent
                size: Theme.u(8)
                color: row.mark
            }
        }
        Row {
            id: controlRow
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(6)
        }
    }
}
