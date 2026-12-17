import QtQuick
import Wild.Ui
import WildMessages.Backend

// Messages: the conversation list, conversations pushed over it.
AppWindow {
    id: win
    title: Platform.demo ? qsTr("Messages (demo)") : qsTr("Messages")
    color: Theme.bgApp
    reducedMotion: Platform.reducedMotion
    textScale: Platform.textScale
    previewChrome: Platform.previewChrome
    // Started by the session to receive texts: no window until opened.
    visible: !Launcher.daemon
    initialPage: Component { ThreadsPage { app: win } }

    readonly property Component conversationPage: Component { ConversationPage { app: win } }
    readonly property Component newMessagePage: Component { NewMessagePage { app: win } }

    function openThread(thread, attachments, draft) {
        Store.markRead(thread)
        win.stack.push(conversationPage, { thread: thread, attachments: attachments || [], draft: draft || "" })
    }

    function compose(number, attachments) {
        while (win.stack.depth > 1) win.stack.pop()
        if (number.length > 0) openThread(Store.threadFor(number), attachments)
        else win.stack.push(newMessagePage, { attachments: attachments })
    }

    function bringUp() {
        win.visible = true
        win.raise()
        win.requestActivate()
    }

    Connections {
        target: Launcher
        function onComposeRequested(number, attachments) { win.compose(number, attachments); win.bringUp() }
        function onShowRequested() { win.bringUp() }
    }

    Component.onCompleted: Qt.callLater(start)
    function start() {
        if (Launcher.composeAsked) compose(Launcher.composeNumber, Launcher.composeAttachments)
        else if (Platform.startState === "conversation" && Platform.demo)
            openThread(Store.threadFor("+447700900001"), [], qsTr("I'm nearly there"))
    }
}
