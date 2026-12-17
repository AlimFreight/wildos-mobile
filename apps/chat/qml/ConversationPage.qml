import QtQuick
import Wild.Ui
import WildChat.Backend

// The Conversation board: back, who and their status, a menu button where
// the board has Call (calls are not in this version); messages from the
// bottom up; the composer. The system keyboard pushes it all up.
Item {
    id: page
    property var app
    property Item pageStack
    property var chatId: 0

    property var replyTo: null   // { id, name, text }
    property var editing: null   // { id, text }
    property var sharedFiles: []
    property string sharedText

    readonly property string kind: Telegram.chatKind(chatId)
    readonly property string title: Telegram.chatTitle(chatId)
    property string status: Telegram.chatStatus(chatId)
    property string typing: Telegram.typingText(chatId)
    property bool canPost: Telegram.canPost(chatId)
    property bool member: Telegram.isMember(chatId)

    function back() {
        if (composer.text.length > 0 && editing) { cancelCompose(); return }
        pageStack.pop()
    }

    function setDraft(t) {
        composer.text = t
        composer.focusField()
    }

    function cancelCompose() {
        if (editing) composer.text = ""
        replyTo = null
        editing = null
    }

    Component.onCompleted: {
        Telegram.openChatId = chatId
        for (let i = 0; i < sharedFiles.length; i++) messages.sendMedia(sharedFiles[i], "", 0)
        if (sharedText.length > 0) setDraft(sharedText)
    }
    Component.onDestruction: if (Telegram.openChatId === chatId) Telegram.openChatId = 0

    Connections {
        target: Telegram
        function onChatChanged(id) {
            if (id !== page.chatId) return
            page.status = Telegram.chatStatus(page.chatId)
            page.canPost = Telegram.canPost(page.chatId)
            page.member = Telegram.isMember(page.chatId)
        }
        function onUserChanged() { page.status = Telegram.chatStatus(page.chatId) }
        function onTypingChanged(id) { if (id === page.chatId) page.typing = Telegram.typingText(page.chatId) }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    MessageModel {
        id: messages
        chatId: page.chatId
        onFailed: (message) => page.app.toast(message.length > 0 ? message : qsTr("Could not send that"))
    }

    Item {
        id: header
        y: Theme.topInset
        width: parent.width
        height: Theme.u(12 + 44 + 12) + 1
        z: 2

        RoundButton {
            id: back
            x: Theme.u(16)
            y: Theme.u(12)
            icon: "back"
            Accessible.name: qsTr("Back")
            onClicked: page.pageStack.pop()
        }
        ChatAvatar {
            id: avatar
            anchors.left: back.right
            anchors.leftMargin: Theme.u(12)
            anchors.verticalCenter: back.verticalCenter
            name: page.title
            kind: page.kind
            photo: Telegram.chatPhoto(page.chatId)
            size: 40
        }
        Column {
            anchors.left: avatar.right
            anchors.leftMargin: Theme.u(12)
            anchors.right: more.left
            anchors.rightMargin: Theme.u(12)
            anchors.verticalCenter: back.verticalCenter
            Row {
                spacing: Theme.u(5)
                width: parent.width
                Icon {
                    visible: page.kind === "secret"
                    anchors.verticalCenter: parent.verticalCenter
                    name: "lock"
                    size: 15
                    color: Theme.accent
                }
                Label {
                    width: Math.min(implicitWidth, parent.width - Theme.u(20))
                    text: page.title
                    size: 17
                    weight: 600
                    elide: Text.ElideRight
                }
            }
            Label {
                width: parent.width
                text: page.typing.length > 0 && !typingShown ? page.typing : page.status
                readonly property bool typingShown: page.kind === "private" || page.kind === "secret"
                size: 13
                color: page.typing.length > 0 && !typingShown ? Theme.accent : Theme.textSecondary
                elide: Text.ElideRight
            }
        }
        RoundButton {
            id: more
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(16)
            y: Theme.u(12)
            icon: "none"
            iconSize: 0
            Accessible.name: qsTr("Chat options")
            Icon {
                anchors.centerIn: parent
                size: 20
                path: "M12 5h.01M12 12h.01M12 19h.01"
            }
            onClicked: chatSheet.show(page.chatId)
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.surface2
        }
        Pressable {
            anchors.left: avatar.left
            anchors.right: more.left
            height: parent.height
            onClicked: chatSheet.show(page.chatId)
        }
    }

    // Incoming messages are reported read as their rows are drawn, which
    // with no cache buffer is when they come on screen.
    property var unseen: []
    Timer {
        id: viewFlush
        interval: 400
        onTriggered: {
            messages.viewed(page.unseen)
            page.unseen = []
        }
    }
    function seen(id) {
        unseen.push(id)
        viewFlush.restart()
    }

    ScrollList {
        id: list
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: bottomArea.top
        verticalLayoutDirection: ListView.BottomToTop
        topMargin: Theme.u(14)
        bottomMargin: Theme.u(14)
        spacing: Theme.u(8)
        model: messages
        cacheBuffer: 0
        onAtYBeginningChanged: if (atYBeginning && count > 0) messages.loadOlder()
        // The keyboard shrinks the list; keep the newest messages in view.
        onHeightChanged: if (!moving) positionViewAtBeginning()
        onCountChanged: if (count > 0 && count < 12) messages.loadOlder()

        header: Column {
            width: list.width
            spacing: Theme.u(8)
            topPadding: typingBubble.visible || sponsor.visible ? Theme.u(8) : 0
            TypingBubble {
                id: typingBubble
                visible: page.typing.length > 0 && (page.kind === "private" || page.kind === "secret")
                x: Theme.u(14)
            }
            SponsoredCard {
                id: sponsor
                visible: messages.sponsored.messageId !== undefined
                x: Theme.u(14)
                width: list.width - Theme.u(28)
                info: messages.sponsored
                onInfoChanged: if (info.messageId !== undefined) messages.viewed([info.messageId])
                onOpened: (url) => {
                    messages.openSponsor(messages.sponsored.messageId)
                    if (url.length > 0) App.openUrl(url)
                }
            }
        }

        delegate: MessageRow {
            width: list.width
            listWidth: list.width
            chatKind: page.kind
            onLongPressed: (row) => messageSheet.show(row)
            onReplyTapped: (id) => {
                const r = messages.rowOf(id)
                if (r >= 0) list.positionViewAtIndex(r, ListView.Center)
            }
            onMediaTapped: (url, video, thumb, fileId) => page.app.view(url, video, thumb, fileId)
            onLinkTapped: (url) => App.openUrl(url)
            onReact: (id, emoji) => messages.react(id, emoji)
            onVisibleIncoming: (id) => page.seen(id)
            onRetry: (id) => messages.retry(id)
            onHeard: (id) => messages.listened(id)
        }
    }

    Label {
        visible: list.count === 0 && !messages.loading && messages.atStart
        anchors.centerIn: list
        width: parent.width - Theme.u(80)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: page.kind === "secret" ? qsTr("Messages here are encrypted end to end and stay on the two phones. Telegram's servers cannot read them.")
            : qsTr("No messages here yet")
        size: 15
        color: Theme.textSecondary
    }

    Column {
        id: bottomArea
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.bottomInset

        // Reply or edit: what the message answers, above the field.
        Item {
            visible: page.replyTo !== null || page.editing !== null
            width: parent.width
            height: visible ? Theme.u(52) : 0
            Rectangle {
                x: Theme.u(20)
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.u(3)
                height: Theme.u(34)
                radius: width / 2
                color: Theme.accent
            }
            Column {
                x: Theme.u(32)
                width: parent.width - Theme.u(32 + 60)
                anchors.verticalCenter: parent.verticalCenter
                Label {
                    text: page.editing ? qsTr("Editing") : page.replyTo ? qsTr("Replying to %1").arg(page.replyTo.name) : ""
                    size: 13
                    weight: 600
                    color: Theme.accent
                }
                Label {
                    width: parent.width
                    text: page.editing ? page.editing.text : page.replyTo ? page.replyTo.text : ""
                    size: 14
                    color: Theme.textSecondary
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
            }
            Item {
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(8)
                width: Theme.u(44)
                height: width
                anchors.verticalCenter: parent.verticalCenter
                Icon { anchors.centerIn: parent; name: "close"; size: 20; color: Theme.textSecondary }
                MouseArea { anchors.fill: parent; onClicked: page.cancelCompose() }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Cancel")
            }
        }

        Composer {
            id: composer
            visible: page.canPost
            width: parent.width
            chatId: page.chatId
            canAttach: Telegram.canSendMedia(page.chatId) && !page.editing
            editing: page.editing !== null
            onSend: (text) => {
                if (page.editing) messages.edit(page.editing.id, text)
                else messages.sendText(text, page.replyTo ? page.replyTo.id : 0)
                composer.text = ""
                page.replyTo = null
                page.editing = null
            }
            onAttach: attachSheet.show()
            onTyped: messages.typing(false)
            onRecording: messages.typing(true)
            onVoice: (path, seconds, waveform) => {
                messages.sendVoice(path, seconds, waveform, page.replyTo ? page.replyTo.id : 0)
                page.replyTo = null
            }
            onVoiceError: (error) => page.app.toast(error === "denied" ? qsTr("The microphone is off for %1. Turn it on in Settings, Privacy.").arg(App.name)
                                                   : error === "switched-off" ? qsTr("The microphone is switched off in quick controls")
                                                   : error === "absent" ? qsTr("This phone has no microphone it can use")
                                                   : qsTr("Could not record"))
        }

        // Channels and groups where this person cannot write say why, and
        // offer to join where joining is what is missing.
        Item {
            visible: !page.canPost
            width: parent.width
            height: visible ? Theme.u(72) : 0
            Button {
                visible: !page.member
                anchors.centerIn: parent
                width: parent.width - Theme.u(32)
                text: page.kind === "channel" ? qsTr("Join channel") : qsTr("Join group")
                style: "primary"
                size: "medium"
                busy: Telegram.busy
                onClicked: Telegram.joinChat(page.chatId)
            }
            Label {
                visible: page.member
                anchors.centerIn: parent
                width: parent.width - Theme.u(48)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: page.kind === "channel" ? qsTr("Only the channel's admins post here")
                    : page.kind === "secret" ? qsTr("This secret chat is not ready yet")
                    : qsTr("You cannot send messages here")
                size: 14
                color: Theme.textSecondary
            }
        }
    }

    AttachSheet {
        id: attachSheet
        anchors.fill: parent
        app: page.app
        onSendFiles: (paths, caption) => {
            for (let i = 0; i < paths.length; i++)
                messages.sendMedia(paths[i], i === 0 ? caption : "", i === 0 && page.replyTo ? page.replyTo.id : 0)
            page.replyTo = null
        }
        onCamera: page.pageStack.push(page.app.cameraPage, { target: messages })
    }

    MessageSheet {
        id: messageSheet
        anchors.fill: parent
        model: messages
        onReply: (id, name, text) => {
            page.editing = null
            page.replyTo = { id: id, name: name, text: text }
            composer.focusField()
        }
        onEdit: (id, text) => {
            page.replyTo = null
            page.editing = { id: id, text: text }
            composer.text = text
            composer.focusField()
        }
        onSaved: (name) => page.app.toast(name.length > 0 ? qsTr("Saved as %1").arg(name) : qsTr("Could not save it"))
        onCopied: page.app.toast(qsTr("Copied"))
    }

    ChatSheet {
        id: chatSheet
        anchors.fill: parent
        app: page.app
        inChat: true
    }
}
