import QtQuick
import Wild.Ui
import Zignal

// Long press on a message: the reactions Signal offers first, then reply,
// copy, edit and delete. Edit and delete only for your own messages, and
// edit only within Signal's 24 hours.
Item {
    id: root
    property var msg: null
    signal react(var m, string emoji)
    signal reply(var m)
    signal edit(var m)
    signal remove(var m)

    visible: sheet.open || settling.running
    Timer { id: settling; interval: Theme.moveMs }
    Connections { target: sheet; function onOpenChanged() { if (!sheet.open) settling.restart() } }
    function show(m) { msg = m; sheet.open = true }

    readonly property bool mine: msg !== null && msg.outgoing === true
    readonly property bool canEdit: mine && !msg.deleted && (msg.body || "").length > 0
        && Date.now() - msg.time < 24 * 3600 * 1000
    readonly property bool canDelete: mine && !msg.deleted && Date.now() - msg.time < 24 * 3600 * 1000

    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: sheet.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; enabled: sheet.open; onClicked: sheet.open = false }
    }

    Sheet {
        id: sheet
        open: false
        height: Theme.u(400)
        onClosed: open = false
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.u(6)
            visible: root.msg !== null && !root.msg.deleted
            Repeater {
                model: ["❤️", "👍", "👎", "😂", "😮", "😢"]
                delegate: Rectangle {
                    required property string modelData
                    readonly property bool chosen: root.msg !== null
                        && (root.msg.reactions || []).some(r => r.sender === Signal.account && r.emoji === modelData)
                    width: Theme.u(50)
                    height: width
                    radius: width / 2
                    color: chosen ? Theme.surface4 : Theme.surface2
                    border.color: chosen ? Theme.accent : "transparent"
                    border.width: chosen ? Theme.u(2) : 0
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData
                    Text {
                        anchors.centerIn: parent
                        text: modelData
                        font.family: "Noto Color Emoji"
                        font.pixelSize: Theme.fs(22)
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: { root.react(root.msg, modelData); sheet.open = false }
                    }
                }
            }
        }

        ListGroup {
            width: parent.width
            ListRow {
                title: qsTr("Reply")
                icon: "arrow"
                chevron: false
                visible: root.msg !== null && !root.msg.deleted
                onClicked: { root.reply(root.msg); sheet.open = false }
            }
            ListRow {
                title: qsTr("Copy text")
                icon: "text"
                chevron: false
                visible: root.msg !== null && !root.msg.deleted && (root.msg.body || "").length > 0
                onClicked: { copier.text = root.msg.body; copier.selectAll(); copier.copy(); sheet.open = false }
            }
            ListRow {
                title: qsTr("Edit")
                icon: "text"
                chevron: false
                visible: root.canEdit
                onClicked: { root.edit(root.msg); sheet.open = false }
            }
            ListRow {
                title: qsTr("Delete for everyone")
                icon: "trash"
                iconColor: Theme.textDestructive
                titleColor: Theme.textDestructive
                chevron: false
                visible: root.canDelete
                onClicked: { root.remove(root.msg); sheet.open = false }
            }
        }
    }

    TextEdit { id: copier; visible: false }
}
