import QtQuick
import Wild.Ui
import WildChat.Backend

// Signing in, the chat list, and conversations pushed over it. Which first
// page shows follows TDLib's sign-in state.
AppWindow {
    id: win
    title: App.demo ? qsTr("%1 (demo)").arg(App.name) : App.name
    color: Theme.bgApp
    previewChrome: App.previewChrome

    readonly property string stage: Telegram.authState === "unconfigured" ? "unconfigured"
                                  : Telegram.authState === "ready" ? "chats"
                                  : "sign-in"
    initialPage: stage === "unconfigured" ? notConfiguredPage : stage === "chats" ? chatsPage : signInPage

    readonly property Component chatsPage: Component { ChatsPage { app: win } }
    readonly property Component signInPage: Component { SignInPage { app: win } }
    readonly property Component notConfiguredPage: Component { NotConfiguredPage { app: win } }
    readonly property Component conversationPage: Component { ConversationPage { app: win } }
    readonly property Component settingsPage: Component { SettingsPage { app: win } }
    readonly property Component cameraPage: Component { CameraPage { app: win } }

    property string shownStage: stage
    onStageChanged: {
        if (stage === shownStage) return
        // TDLib closing and opening again around the background receiver is
        // not a sign-out; the chats stay.
        if (shownStage === "chats" && ["starting", "closing", "closed"].indexOf(Telegram.authState) >= 0) return
        shownStage = stage
        win.stack.replaceAll(stage === "chats" ? chatsPage : stage === "unconfigured" ? notConfiguredPage : signInPage, {})
    }

    function openChat(chatId) {
        if (stage !== "chats") return
        while (win.stack.depth > 1) win.stack.pop()
        // Something shared from another app goes to the first chat picked.
        let shared = { files: [], text: "" }
        if (App.shareDir.length > 0) {
            shared = { files: Gallery.sharedFiles(App.shareDir), text: Gallery.sharedText(App.shareDir) }
            App.shareDone()
        }
        win.stack.push(conversationPage, { chatId: chatId, sharedFiles: shared.files, sharedText: shared.text })
    }

    function toast(text) { toaster.show(text) }

    Connections {
        target: Telegram
        function onChatCreated(id) { win.openChat(id) }
        function onErrorChanged() { if (win.stage === "chats" && Telegram.error.length > 0) win.toast(Telegram.error) }
    }

    Toast { id: toaster }

    MediaViewer { id: viewer; anchors.fill: parent; z: 50 }
    function view(url, isVideo, thumb, fileId) { viewer.show(url, isVideo, thumb, fileId) }

    Component.onCompleted: Qt.callLater(start)
    function start() {
        if (App.startPage === "conversation") { openChat(10); win.stack.currentItem.setDraft(qsTr("I'm nearly there")) }
        else if (App.startPage === "group") openChat(12)
        else if (App.startPage === "photos") openChat(11)
        else if (App.startPage === "channel") openChat(14)
        else if (App.startPage === "settings") win.stack.push(settingsPage, {})
        else if (App.startPage === "archive") win.stack.currentItem.archive = true
    }
}
