import QtQuick
import Wild.Ui
import WildChat.Backend

// One chat in the list: its picture or initial, the name with a lock for
// secret chats, the last message (or who is typing), the time and the unread
// count. A long press offers pin, mute, archive and read.
Item {
    id: row
    required property var chatId
    required property string title
    required property string last
    required property string time
    required property int unread
    required property int mentions
    required property bool pinned
    required property bool muted
    required property string kind
    required property url photo
    required property bool outgoing
    required property bool read
    required property string typing
    required property bool draft
    required property string sender
    signal open(var id)
    signal menu(var id)

    height: Theme.u(76)
    Accessible.role: Accessible.Button
    Accessible.name: title + (unread > 0 ? ", " + qsTr("%n unread", "", unread) : "") + ", " + last

    ChatAvatar {
        id: avatar
        x: Theme.u(20)
        anchors.verticalCenter: parent.verticalCenter
        name: row.title
        photo: row.photo
        kind: row.kind
        size: 52
    }

    Column {
        id: texts
        anchors.left: avatar.right
        anchors.leftMargin: Theme.u(14)
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(20)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(3)
        Item {
            width: parent.width
            height: nameLabel.height
            Row {
                id: nameRow
                spacing: Theme.u(5)
                width: parent.width - timeLabel.width - Theme.u(8)
                Icon {
                    visible: row.kind === "secret"
                    anchors.verticalCenter: parent.verticalCenter
                    name: "lock"
                    size: 15
                    color: Theme.accent
                }
                Label {
                    id: nameLabel
                    width: Math.min(implicitWidth, nameRow.width - (row.kind === "secret" ? Theme.u(20) : 0) - (row.muted ? Theme.u(20) : 0))
                    font.family: Theme.fontUi
                    text: row.title
                    size: 17
                    weight: 600
                    elide: Text.ElideRight
                    color: row.kind === "secret" ? Theme.textTrust : Theme.textPrimary
                }
                Icon {
                    visible: row.muted
                    anchors.verticalCenter: parent.verticalCenter
                    name: "speakerOff"
                    size: 15
                    color: Theme.textSecondary
                }
            }
            Label {
                id: timeLabel
                anchors.right: parent.right
                anchors.verticalCenter: nameRow.verticalCenter
                text: row.time
                size: 13
                color: row.unread > 0 && !row.muted ? Theme.accent : Theme.textSecondary
            }
        }
        Item {
            width: parent.width
            height: lastLabel.height
            Label {
                id: lastLabel
                width: parent.width - badges.width - (badges.width > 0 ? Theme.u(8) : 0)
                font.family: Theme.fontUi
                textFormat: Text.StyledText
                text: row.typing.length > 0 ? "<font color=\"" + Theme.accent + "\">" + row.typing + "</font>"
                    : row.draft ? "<font color=\"" + Theme.textDestructive + "\">" + qsTr("Draft") + ":</font> " + row.last.replace(/</g, "&lt;")
                    : (row.sender.length > 0 ? "<font color=\"#ffffff\">" + row.sender.replace(/</g, "&lt;") + ":</font> " : "") + row.last.replace(/</g, "&lt;")
                size: 15
                color: row.unread > 0 ? Theme.textBody : Theme.textSecondary
                elide: Text.ElideRight
                maximumLineCount: 1
            }
            Row {
                id: badges
                anchors.right: parent.right
                anchors.verticalCenter: lastLabel.verticalCenter
                spacing: Theme.u(6)
                Rectangle {
                    visible: row.mentions > 0
                    width: Theme.u(22)
                    height: width
                    radius: width / 2
                    color: Theme.accent
                    Label { anchors.centerIn: parent; text: "@"; size: 13; weight: 700; color: Theme.accentInk }
                }
                Item {
                    visible: row.unread > 0
                    width: Math.max(Theme.u(22), count.implicitWidth + Theme.u(12))
                    height: Theme.u(22)
                    Rectangle {
                        anchors.fill: parent
                        radius: height / 2
                        color: Theme.surface3
                        visible: row.muted
                    }
                    AccentFill { anchors.fill: parent; radius: height / 2; visible: !row.muted }
                    Label {
                        id: count
                        anchors.centerIn: parent
                        text: row.unread > 999 ? "999+" : row.unread
                        size: 12
                        weight: 700
                        color: row.muted ? Theme.textPrimary : Theme.accentInk
                    }
                }
                Icon {
                    visible: row.pinned && row.unread === 0 && row.mentions === 0
                    size: 16
                    color: Theme.textSecondary
                    path: "M12 17v5M9 10.8V4h6v6.8l3 3.2H6z"
                }
                Icon {
                    visible: row.outgoing && row.unread === 0 && !row.pinned && row.typing.length === 0 && !row.draft
                    size: 16
                    color: row.read ? Theme.accent : Theme.textSecondary
                    path: row.read ? "M2 12.5l4.5 4.5L15 8.5M9.5 16.5L11 18l9-9.5" : "M5 12.5l4.5 4.5L19 7.5"
                }
            }
        }
    }
    Rectangle {
        anchors.left: texts.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.surface2
    }
    Pressable {
        anchors.fill: parent
        onClicked: row.open(row.chatId)
        onPressAndHold: row.menu(row.chatId)
    }
}
