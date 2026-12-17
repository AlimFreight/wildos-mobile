import QtQuick

// Asks before something that cannot be undone ("Uninstall Messages?").
// Fill the page (put it in Page.overlay), set open to show it. The dim
// fades in while the sheet rises from the bottom edge. The buttons say
// what happens; there is never an "OK".
Item {
    id: confirm
    property bool open: false
    property string title
    property string body
    property string confirmText
    property string cancelText: qsTr("Keep it")
    property bool destructive: true
    property bool busy: false
    signal confirmed()
    signal cancelled()

    anchors.fill: parent
    visible: open || scrim.opacity > 0

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "black"
        opacity: confirm.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea {
            anchors.fill: parent
            enabled: confirm.open
            onClicked: { confirm.open = false; confirm.cancelled() }
        }
    }

    Sheet {
        id: sheet
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: contentColumn.implicitHeight + Theme.u(10 + 5 + 16) + Theme.u(24) + Theme.bottomInset
        open: confirm.open
        onClosed: { confirm.open = false; confirm.cancelled() }

        Column {
            id: contentColumn
            width: parent.width
            spacing: Theme.u(10)
            Label {
                width: parent.width
                text: confirm.title
                size: 20
                weight: 600
                wrapMode: Text.WordWrap
            }
            Label {
                width: parent.width
                visible: confirm.body.length > 0
                text: confirm.body
                size: 15
                color: Theme.textSecondary
                wrapMode: Text.WordWrap
            }
            Gap { size: 6 }
            Button {
                width: parent.width
                text: confirm.confirmText
                style: confirm.destructive ? "destructive" : "primary"
                busy: confirm.busy
                onClicked: confirm.confirmed()
            }
            Button {
                width: parent.width
                text: confirm.cancelText
                style: "secondary"
                onClicked: { confirm.open = false; confirm.cancelled() }
            }
        }
    }
}
