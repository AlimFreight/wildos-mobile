import QtQuick
import Wild.Ui
import Wild.Platform
import Zignal

// Zignal: the first screens until there is an account, then the
// conversation list with conversations pushed over it.
AppWindow {
    id: win
    title: Branding.appName
    color: Theme.bgApp
    // The receiver (platform level 2 background) starts with no window.
    visible: true

    initialPage: Component { StartPage { app: win } }

    readonly property Component welcomePage: Component { WelcomePage { app: win } }
    readonly property Component registerPage: Component { RegisterPage { app: win } }
    readonly property Component linkPage: Component { LinkPage { app: win } }
    readonly property Component threadsPage: Component { ThreadsPage { app: win } }
    readonly property Component conversationPage: Component { ConversationPage { app: win } }
    readonly property Component safetyPage: Component { SafetyNumberPage { app: win } }
    readonly property Component settingsPage: Component { SettingsPage { app: win } }

    // Thread titles and the list's rows, shared by every page.
    property var threads: []
    property var titles: ({})
    property var unread: ({})

    function title(thread) {
        return titles[thread] || ""
    }

    function reloadThreads() {
        Signal.command({ op: "threads" }, function (r) {
            if (!r.threads) return
            const t = {}
            for (const th of r.threads) t[th.id] = th.self ? qsTr("Note to self") : (th.title || th.phone || qsTr("Unknown"))
            win.titles = t
            win.threads = r.threads.filter(th => th.last !== undefined || th.group)
                .sort((a, b) => (b.last ? b.last.time : 0) - (a.last ? a.last.time : 0))
        })
    }

    function openThread(thread) {
        while (win.stack.depth > 1) win.stack.pop()
        const u = Object.assign({}, win.unread)
        delete u[thread]
        win.unread = u
        // Something shared to the app goes into the composer of the
        // conversation the person picks.
        const props = { thread: thread }
        if (Shell.shared.length > 0 || Shell.sharedText.length > 0) {
            props.pending = Shell.shared.map(f => ({ path: f.path, fileName: f.name, contentType: "" }))
            props.draft = Shell.sharedText
            Shell.clearShared()
        }
        win.stack.push(conversationPage, props)
    }

    property bool handingBack: false
    Connections {
        target: Platform
        function onReceiverStarted(ok) {
            if (!win.handingBack) return
            win.handingBack = false
            // Without the background permission there is no receiver: a
            // closed window ends the app, one merely hidden keeps Signal.
            if (ok || !win.visible) Qt.quit()
            else Shell.reclaimApp()
        }
    }

    function bringUp() {
        win.visible = true
        win.raise()
        win.requestActivate()
    }

    // The engine says where the person is: no account yet, part way through
    // setting one up, or ready.
    function follow() {
        const s = Signal.state
        if (s === "ready") {
            if (!(win.stack.currentItem instanceof ThreadsPage) && !(win.stack.currentItem instanceof ConversationPage))
                win.stack.replaceAll(threadsPage, {})
            reloadThreads()
        } else if (s === "setup" && win.stack.depth === 1 && !(win.stack.currentItem instanceof WelcomePage)) {
            win.stack.replaceAll(welcomePage, {})
        }
    }

    Connections {
        target: Signal
        function onStateChanged() { win.follow() }
        function onThreadsChanged() { win.reloadThreads() }
        function onMessage(m) {
            if (!m.outgoing && Shell.visibleThread !== m.thread) {
                const u = Object.assign({}, win.unread)
                u[m.thread] = (u[m.thread] || 0) + 1
                win.unread = u
            }
            win.reloadThreads()
        }
    }

    Connections {
        target: Shell
        function onOpenThreadChanged() { if (Signal.state === "ready") win.openThread(Shell.openThread) }
        function onRaiseRequested() { win.bringUp() }
        function onSharedChanged() {
            if (Shell.shared.length > 0 || Shell.sharedText.length > 0)
                while (win.stack.depth > 1) win.stack.pop()
        }
        // Off the screen for good (or closed): give Signal back to the
        // receiver, which the freezer leaves running.
        function onHandBackRequested() {
            win.handingBack = true
            Shell.releaseApp()
            Platform.startReceiver()
        }
    }

    Component.onCompleted: Qt.callLater(follow)
}
