import QtQuick
import Wild.Ui
import WildReel
import "Fmt.js" as Fmt

// Reel: YouTube without an account, ads or tracking. Subscriptions,
// playlists, history and downloads live only on this phone (Store). The
// player sits over every page: full size on top of the video's details, or
// a small floating window in a corner while you browse (WatchView).
AppWindow {
    id: win
    title: qsTr("Reel")
    color: Theme.bgApp
    textScale: Device.textScale
    previewChrome: Device.previewChrome
    initialPage: Component { HomePage { app: win } }

    property var subscriptions: Store.load("subscriptions", [])
    property var playlists: Store.load("playlists", [])
    property var history: Store.load("history", [])
    property var downloads: Store.load("downloads", [])
    property var settings: Object.assign({
        quality: 720,
        background: true,
        sponsorBlock: false,
        sponsorCategories: ["sponsor", "selfpromo", "interaction"],
        keepHistory: true
    }, Store.load("settings", {}))

    // Space the floating player keeps free at the bottom of lists.
    readonly property real playerReserve: watch.mode === "mini" ? Theme.u(99 + 24) : 0

    function setting(key, value) {
        const s = Object.assign({}, settings)
        s[key] = value
        settings = s
        Store.save("settings", s)
    }

    function toast(text) { toastItem.show(text) }

    function watchVideo(item, queue) {
        watch.open(item, queue || [])
    }

    function openChannel(id, title) {
        if (!id) return
        if (watch.mode === "full") watch.minimise()
        win.push(Qt.resolvedUrl("ChannelPage.qml"), { app: win, channelId: id, title: title || "" })
    }

    function openPlaylist(id, title) {
        if (watch.mode === "full") watch.minimise()
        win.push(Qt.resolvedUrl("PlaylistPage.qml"), { app: win, playlistId: id, title: title || "" })
    }

    function openLocalPlaylist(id) {
        win.push(Qt.resolvedUrl("LocalPlaylistPage.qml"), { app: win, localId: id })
    }

    // Subscriptions: the channel's id, name and picture; nothing goes to
    // YouTube, the feed reads each channel's public RSS file.
    function isSubscribed(id) {
        return subscriptions.some(s => s.id === id)
    }
    function toggleSubscription(channel) {
        let list = subscriptions.slice()
        if (isSubscribed(channel.id)) {
            list = list.filter(s => s.id !== channel.id)
            toast(qsTr("Unsubscribed from %1").arg(channel.title))
        } else {
            list.push({ id: channel.id, title: channel.title, thumb: channel.thumb || "" })
            list.sort((a, b) => a.title.localeCompare(b.title))
            toast(qsTr("Subscribed to %1").arg(channel.title))
        }
        subscriptions = list
        Store.save("subscriptions", list)
    }

    function slim(v) {
        return { kind: "video", id: v.id, title: v.title, thumb: v.thumb || "", duration: v.duration || 0,
                 channelId: v.channelId || "", channelName: v.channelName || "" }
    }

    function remember(video) {
        if (!settings.keepHistory) return
        const h = [slim(video)].concat(history.filter(x => x.id !== video.id)).slice(0, 200)
        h[0].watched = Math.floor(Date.now() / 1000)
        history = h
        Store.save("history", h)
    }
    function clearHistory() {
        history = []
        Store.save("history", [])
    }

    function createPlaylist(title) {
        const p = { id: "local-" + Date.now(), title: title, items: [] }
        playlists = playlists.concat([p])
        Store.save("playlists", playlists)
        return p.id
    }
    function addToPlaylist(playlistId, video) {
        playlists = playlists.map(p => {
            if (p.id !== playlistId || p.items.some(x => x.id === video.id)) return p
            return Object.assign({}, p, { items: p.items.concat([slim(video)]) })
        })
        Store.save("playlists", playlists)
        const p = playlists.find(x => x.id === playlistId)
        toast(qsTr("Saved to %1").arg(p ? p.title : ""))
    }
    function removeFromPlaylist(playlistId, videoId) {
        playlists = playlists.map(p => p.id !== playlistId ? p
            : Object.assign({}, p, { items: p.items.filter(x => x.id !== videoId) }))
        Store.save("playlists", playlists)
    }
    function deletePlaylist(playlistId) {
        playlists = playlists.filter(p => p.id !== playlistId)
        Store.save("playlists", playlists)
    }
    function askSave(video) {
        saveSheet.video = video
        saveSheet.open = true
    }

    // Downloads go to the Videos folder (files:videos), one file each.
    function downloaded(id) {
        return downloads.find(d => d.id === id)
    }
    function download(video) {
        if (downloaded(video.id) || Downloads.isActive(video.id)) return
        toast(qsTr("Saving to Videos"))
        Engine.call({ op: "player", id: video.id, maxHeight: settings.quality, maxAudioKbps: 160 }, (p, error, kind) => {
            if (!p) { toast(Fmt.problem(kind)); return }
            const base = Device.videosFolder + "/" + Device.safeName(p.title || video.title) + " [" + video.id + "]"
            Downloads.start(video.id, p, base, slim(Object.assign({}, video, { title: p.title || video.title })))
        })
    }
    function deleteDownload(id) {
        const d = downloaded(id)
        if (d) Device.remove(d.path)
        downloads = downloads.filter(x => x.id !== id)
        Store.save("downloads", downloads)
    }
    Connections {
        target: Downloads
        function onFinished(id, path, meta) {
            const entry = Object.assign({}, meta, { path: path, size: Device.fileSize(path), saved: Math.floor(Date.now() / 1000) })
            win.downloads = [entry].concat(win.downloads.filter(x => x.id !== id))
            Store.save("downloads", win.downloads)
            win.toast(qsTr("Saved to Videos"))
        }
        function onFailed(id, message) { win.toast(message) }
    }

    function share(item) {
        shareTarget = item
        sharing = true
    }
    property var shareTarget: null
    property bool sharing: false
    function linkFor(item) {
        if (!item) return ""
        if (item.kind === "channel") return "https://www.youtube.com/channel/" + item.id
        if (item.kind === "playlist") return "https://www.youtube.com/playlist?list=" + item.id
        const t = item.at > 0 ? "&t=" + Math.floor(item.at) : ""
        return "https://www.youtube.com/watch?v=" + item.id + t
    }

    WatchView {
        id: watch
        anchors.fill: parent
        app: win
        z: 10
    }

    ShareSheet {
        anchors.fill: parent
        z: 20
        open: win.sharing
        title: win.shareTarget ? win.shareTarget.title : ""
        subtitle: win.linkFor(win.shareTarget).replace("https://www.", "")
        thumbnail: win.shareTarget ? (win.shareTarget.thumb || "") : ""
        apps: [{ name: qsTr("Browser"), icon: win.browserIcon }]
        stripMetadata: true
        onClosed: win.sharing = false
        onStripToggled: (on) => {}
        onAppPicked: (i) => {
            Device.openUrl(win.linkFor(win.shareTarget))
            win.sharing = false
        }
        onCopyPicked: {
            Device.copy(win.linkFor(win.shareTarget))
            win.sharing = false
            win.toast(qsTr("Link copied"))
        }
        onSaveToFilesPicked: {
            win.sharing = false
            if (win.shareTarget && win.shareTarget.kind === "video") win.download(win.shareTarget)
            else win.toast(qsTr("Only videos can be saved"))
        }
        onPrintPicked: {
            win.sharing = false
            win.toast(qsTr("No printer is set up"))
        }
    }

    SaveSheet {
        id: saveSheet
        anchors.fill: parent
        z: 21
        app: win
    }

    Toast {
        id: toastItem
        z: 30
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height - height - Theme.u(96) - win.playerReserve - Theme.bottomInset
    }

    // The share sheet takes pictures by address; the Browser icon is drawn
    // once from Wild.Ui and kept as an image.
    property url browserIcon
    AppIcon {
        id: browserArt
        key: "browser"
        size: Theme.u(56)
        x: -width * 4
    }

    // WILD_APP_STATE opens a screen at start, for screenshots and tests:
    // search:WORDS, watch:ID, channel:ID, playlist:ID, library, settings.
    function startAt(state) {
        const i = state.indexOf(":")
        const what = i < 0 ? state : state.substring(0, i)
        const arg = i < 0 ? "" : state.substring(i + 1)
        const home = win.stack.pages[0]
        if (what === "search") { home.tab = "search"; home.search(arg) }
        else if (what === "watch") watchVideo({ kind: "video", id: arg, title: "" }, [])
        else if (what === "mini") { watchVideo({ kind: "video", id: arg, title: "" }, []); watch.minimise() }
        else if (what === "channel") openChannel(arg, "")
        else if (what === "playlist") openPlaylist(arg, "")
        else if (what === "library") home.tab = "library"
        else if (what === "settings") win.push(Qt.resolvedUrl("SettingsPage.qml"), { app: win }, true)
        else if (what === "feed") home.tab = "feed"
    }

    Component.onCompleted: {
        Device.markReady()
        if (Device.startState.length > 0) Qt.callLater(startAt, Device.startState)
        browserArt.grabToImage(r => win.browserIcon = r.url, Qt.size(112, 112))
    }
}
