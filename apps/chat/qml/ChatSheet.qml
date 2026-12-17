import QtQuick
import Wild.Ui
import WildChat.Backend

// What can be done with a chat, from a long press in the list or the
// conversation's menu button: pin, mute, archive, mark read, and for a
// person, start a secret chat.
Item {
    id: menu
    property var app
    property bool inChat: false
    property var chatId: 0
    property bool open: false
    property string kind
    property bool muted
    property bool pinned
    property bool archived

    function show(id) {
        Qt.inputMethod.hide()
        chatId = id
        kind = Telegram.chatKind(id)
        muted = Telegram.chatMuted(id)
        const c = Telegram.chatInfo(id)
        pinned = c.pinned
        archived = c.archived
        open = true
    }
    function close() { open = false }

    visible: open || scrim.opacity > 0
    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "black"
        opacity: menu.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; enabled: menu.open; onClicked: menu.close() }
    }

    Sheet {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: content.height + Theme.u(48) + Theme.bottomInset
        open: menu.open
        onClosed: menu.close()

        Column {
            id: content
            width: parent.width
            spacing: Theme.u(12)
            Label {
                width: parent.width
                text: Telegram.chatTitle(menu.chatId)
                size: 20
                weight: 600
                elide: Text.ElideRight
            }
            Label {
                width: parent.width
                text: Telegram.chatStatus(menu.chatId)
                size: 14
                color: Theme.textSecondary
                elide: Text.ElideRight
            }
            ListGroup {
                width: parent.width
                ListRow {
                    visible: !menu.archived && menu.kind !== "secret"
                    title: menu.pinned ? qsTr("Unpin") : qsTr("Pin to the top")
                    iconStyle: "none"
                    chevron: false
                    onClicked: { Telegram.setPinned(menu.chatId, !menu.pinned); menu.close() }
                }
                ListRow {
                    visible: menu.kind !== "saved"
                    title: menu.muted ? qsTr("Turn on notifications") : qsTr("Mute notifications")
                    iconStyle: "none"
                    chevron: false
                    onClicked: { Telegram.setMuted(menu.chatId, !menu.muted); menu.close() }
                }
                ListRow {
                    visible: !menu.inChat
                    title: qsTr("Mark as read")
                    iconStyle: "none"
                    chevron: false
                    onClicked: { Telegram.markRead(menu.chatId); menu.close() }
                }
                ListRow {
                    visible: menu.kind !== "saved"
                    title: menu.archived ? qsTr("Move out of the archive") : qsTr("Archive")
                    iconStyle: "none"
                    chevron: false
                    onClicked: {
                        Telegram.setArchived(menu.chatId, !menu.archived)
                        menu.close()
                        if (menu.inChat && !menu.archived) menu.app.stack.pop()
                    }
                }
                ListRow {
                    visible: menu.kind === "private"
                    title: qsTr("Start a secret chat")
                    subtitle: qsTr("Encrypted end to end, on this phone only")
                    iconStyle: "none"
                    chevron: false
                    onClicked: { Telegram.startSecretChat(menu.chatId); menu.close() }
                }
            }
        }
    }
}
