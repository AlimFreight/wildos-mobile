import QtQuick
import Wild.Ui
import WildChat.Backend

// The chat list, laid out as Messages' conversation list (Proto.dc.html):
// the title with a gradient button, the search field, then one row per
// chat, pinned ones first. Archived chats sit behind a row of their own.
Item {
    id: page
    property var app
    property Item pageStack
    property bool archive: false

    function back() {
        if (query.text.length > 0) query.text = ""
        else if (archive) archive = false
        else pageStack.pop()
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    ChatListModel {
        id: chats
        archive: page.archive
        query: query.text
    }

    Item {
        id: header
        width: parent.width
        y: Theme.topInset + Theme.u(56 - 34 + 8)
        height: Theme.u(44)

        RoundButton {
            id: backFromArchive
            visible: page.archive
            x: Theme.u(16)
            anchors.verticalCenter: parent.verticalCenter
            icon: "back"
            Accessible.name: qsTr("Back to chats")
            onClicked: page.archive = false
        }
        Label {
            anchors.left: page.archive ? backFromArchive.right : parent.left
            anchors.leftMargin: page.archive ? Theme.u(12) : Theme.u(22)
            anchors.verticalCenter: parent.verticalCenter
            text: page.archive ? qsTr("Archived") : App.name
            size: page.archive ? 24 : 32
            weight: 600
            tracking: -0.015
            Accessible.role: Accessible.Heading
        }
        RoundButton {
            id: settings
            visible: !page.archive
            anchors.right: compose.left
            anchors.rightMargin: Theme.u(10)
            anchors.verticalCenter: parent.verticalCenter
            icon: "none"
            iconSize: 0
            Accessible.name: qsTr("Settings")
            Icon {
                anchors.centerIn: parent
                size: 20
                path: "M12 9a3 3 0 1 0 0 6 3 3 0 0 0 0-6zM19.4 15a1.7 1.7 0 0 0 .3 1.8l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.8-.3 1.7 1.7 0 0 0-1 1.5V21a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.5 1.7 1.7 0 0 0-1.8.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.8 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.5-1.1 1.7 1.7 0 0 0-.3-1.8l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.8.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.8-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.8V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1z"
            }
            onClicked: page.pageStack.push(page.app.settingsPage, {})
        }
        // New chat: there is no address book to pick from (the platform does
        // not give apps contacts), so it starts a search for people, groups
        // and channels by name or username.
        Item {
            id: compose
            visible: !page.archive
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(20)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(44)
            height: width
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("New chat")
            AccentFill { anchors.fill: parent }
            Icon {
                anchors.centerIn: parent
                name: "plus"
                size: 22
                color: Theme.accentInk
            }
            Pressable {
                anchors.fill: parent
                radius: width / 2
                onClicked: query.forceActiveFocus()
            }
        }
    }

    Rectangle {
        id: search
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(14)
        height: Theme.u(50)
        radius: Theme.u(14)
        color: Theme.surface1
        border.color: query.activeFocus ? Theme.accent : Theme.border
        border.width: 1
        Icon {
            id: glass
            x: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            name: "search"
            size: 20
            color: Theme.textSecondary
        }
        TextInput {
            id: query
            anchors.left: glass.right
            anchors.leftMargin: Theme.u(10)
            anchors.right: clear.left
            anchors.rightMargin: Theme.u(8)
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(16)
            selectionColor: Theme.selection
            clip: true
            inputMethodHints: Qt.ImhNoPredictiveText
            Label {
                visible: query.text.length === 0
                anchors.verticalCenter: parent.verticalCenter
                text: query.activeFocus ? qsTr("People, groups and channels") : qsTr("Search")
                size: 16
                color: Theme.textSecondary
            }
            TextSelection {}
        }
        Item {
            id: clear
            visible: query.text.length > 0
            anchors.right: parent.right
            width: Theme.u(44)
            height: parent.height
            Icon { anchors.centerIn: parent; name: "close"; size: 18; color: Theme.textSecondary }
            MouseArea { anchors.fill: parent; onClicked: query.text = "" }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Clear search")
        }
    }

    // Said only when it matters: no network, or catching up after one.
    Label {
        id: connection
        visible: Telegram.connection !== "ready" && !App.demo
        anchors.top: search.bottom
        anchors.topMargin: visible ? Theme.u(10) : 0
        x: Theme.u(22)
        height: visible ? implicitHeight : 0
        text: Telegram.connection === "waiting-network" ? qsTr("Waiting for a connection")
            : Telegram.connection === "updating" ? qsTr("Updating")
            : qsTr("Connecting")
        size: 13
        color: Theme.textSecondary
    }

    // Opened from another app's share sheet: the next chat tapped gets it.
    Rectangle {
        id: shareBar
        visible: App.shareDir.length > 0
        anchors.top: connection.bottom
        anchors.topMargin: visible ? Theme.u(10) : 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        height: visible ? Theme.u(56) : 0
        radius: Theme.u(Theme.radiusBanner)
        color: Theme.surface1
        border.color: Theme.accent
        border.width: 1
        Label {
            x: Theme.u(16)
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - x - cancelShare.width
            text: qsTr("Pick a chat to send it to")
            size: 15
            weight: 600
            elide: Text.ElideRight
        }
        Item {
            id: cancelShare
            anchors.right: parent.right
            width: Theme.u(80)
            height: parent.height
            Label { anchors.centerIn: parent; text: qsTr("Cancel"); size: 15; color: Theme.accent }
            MouseArea { anchors.fill: parent; onClicked: App.shareDone() }
        }
    }

    ScrollList {
        id: list
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: shareBar.bottom
        anchors.topMargin: Theme.u(6)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.bottomInset
        model: chats
        cacheBuffer: Theme.u(600)
        onAtYEndChanged: if (atYEnd && count > 0) chats.loadMore()

        header: Item {
            width: list.width
            height: archiveRow.visible ? archiveRow.height : 0
            Item {
                id: archiveRow
                visible: Telegram.hasArchive && !page.archive && query.text.length === 0
                width: parent.width
                height: Theme.u(64)
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Archived chats")
                Rectangle {
                    id: archiveIcon
                    x: Theme.u(20)
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.u(52)
                    height: width
                    radius: width / 2
                    color: Theme.surface2
                    Icon {
                        anchors.centerIn: parent
                        size: 22
                        color: Theme.textSecondary
                        path: "M21 8v12a1 1 0 0 1-1 1H4a1 1 0 0 1-1-1V8M1 3h22v5H1zM10 12h4"
                    }
                }
                Label {
                    anchors.left: archiveIcon.right
                    anchors.leftMargin: Theme.u(14)
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Archived chats")
                    size: 17
                    weight: 600
                }
                Label {
                    visible: Telegram.unreadArchived > 0
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(20)
                    anchors.verticalCenter: parent.verticalCenter
                    text: Telegram.unreadArchived
                    size: 13
                    color: Theme.textSecondary
                }
                Pressable { anchors.fill: parent; onClicked: page.archive = true }
            }
        }

        delegate: ChatRow {
            width: list.width
            onOpen: (id) => page.app.openChat(id)
            onMenu: (id) => chatSheet.show(id)
        }

        footer: Item {
            width: list.width
            height: chats.searching ? Theme.u(56) : 0
            Label {
                visible: chats.searching
                anchors.centerIn: parent
                text: qsTr("Searching Telegram")
                size: 14
                color: Theme.textSecondary
            }
        }
    }

    Column {
        visible: list.count === 0 && !chats.searching
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: search.bottom
        anchors.topMargin: Theme.u(120)
        width: parent.width - Theme.u(80)
        spacing: Theme.u(8)
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: query.text.length > 0 ? qsTr("Nothing found") : page.archive ? qsTr("Nothing archived") : qsTr("No chats yet")
            size: 20
            weight: 600
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: query.text.length > 0 ? qsTr("Try a name, a @username or a phone number with its country code.")
                : qsTr("Search for a person, group or channel to start.")
            size: 15
            color: Theme.textSecondary
        }
    }

    ChatSheet {
        id: chatSheet
        anchors.fill: parent
        app: page.app
    }
}
