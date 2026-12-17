import QtQuick
import QtMultimedia
import Wild.Ui
import WildEncore
import "Fmt.js" as Fmt

// Encore: YouTube Music without an account. The queue and the player live
// here, under every page; the library (liked songs, saved albums, followed
// artists, playlists, songs kept offline) lives only on this phone.
AppWindow {
    id: win
    title: qsTr("Encore")
    color: Theme.bgApp
    textScale: Device.textScale
    previewChrome: Device.previewChrome
    initialPage: Component { HomePage { app: win } }

    property var liked: Store.load("liked", [])
    property var albums: Store.load("albums", [])
    property var artists: Store.load("artists", [])
    property var playlists: Store.load("playlists", [])
    property var offline: Store.load("offline", [])
    property var recent: Store.load("recent", [])
    property var settings: Object.assign({ quality: "high", autoplay: true }, Store.load("settings", {}))

    // The queue: tracks in order, the one playing, and how it repeats.
    property var queue: []
    property int index: -1
    property string repeat: "off"
    property bool shuffled: false
    readonly property var current: index >= 0 && index < queue.length ? queue[index] : null
    property var nextPlayer: null
    property string loadError
    property bool loading: false
    // How many times the current song's address was fetched again.
    property int refetches: 0

    readonly property bool playing: player.playbackState === MediaPlayer.PlayingState
    readonly property real position: player.position
    readonly property real duration: player.duration > 0 ? player.duration : (current ? (current.duration || 0) * 1000 : 0)
    readonly property real playerReserve: current ? Theme.u(64 + 8) : 0

    function setting(key, value) {
        const s = Object.assign({}, settings)
        s[key] = value
        settings = s
        Store.save("settings", s)
    }
    function toast(text) { toastItem.show(text) }
    function kbps() { return settings.quality === "low" ? 70 : 160 }

    function slim(t) {
        return { kind: "track", id: t.id, title: t.title, thumb: t.thumb || "", duration: t.duration || 0,
                 artistName: t.artistName || "", artistId: t.artistId || "", albumId: t.albumId || "",
                 albumName: t.albumName || "" }
    }

    function playTracks(tracks, start) {
        if (!tracks || tracks.length === 0) return
        queue = tracks.map(slim)
        shuffled = false
        index = Math.max(0, Math.min(start || 0, queue.length - 1))
        loadCurrent()
    }
    function playNext(track) {
        if (!current) { playTracks([track], 0); return }
        const q = queue.slice()
        q.splice(index + 1, 0, slim(track))
        queue = q
        toast(qsTr("Plays next"))
    }
    function addToQueue(track) {
        if (!current) { playTracks([track], 0); return }
        queue = queue.concat([slim(track)])
        toast(qsTr("Added to the queue"))
    }
    function removeFromQueue(i) {
        if (i === index) return
        const q = queue.slice()
        q.splice(i, 1)
        if (i < index) index--
        queue = q
    }
    function jump(i) {
        index = i
        loadCurrent()
    }
    function startRadio(track) {
        Engine.call({ op: "music_radio", id: track.id }, (r, err, kind) => {
            if (!r) { toast(Fmt.problem(kind)); return }
            const rest = r.items.filter(t => t.id !== track.id)
            playTracks([track].concat(rest), 0)
        })
    }
    function shuffle() {
        if (queue.length < 2) return
        const head = queue[index]
        const rest = queue.filter((_, i) => i !== index)
        for (let i = rest.length - 1; i > 0; i--) {
            const j = Math.floor(Math.random() * (i + 1))
            const t = rest[i]; rest[i] = rest[j]; rest[j] = t
        }
        queue = [head].concat(rest)
        index = 0
        shuffled = true
    }

    function offlineFile(id) {
        const o = offline.find(x => x.id === id)
        return o && Device.exists(o.path) ? o.path : ""
    }

    function loadCurrent() {
        const t = current
        if (!t) return
        loadError = ""
        refetches = 0
        player.stop()
        player.source = ""
        Session.metadata = { id: t.id, title: t.title, artist: t.artistName, album: t.albumName,
                             length: (t.duration || 0) * 1000, artUrl: t.thumb }
        Session.canGoNext = true
        Session.canGoPrevious = true
        rememberRecent(t)
        const file = offlineFile(t.id)
        if (file) {
            player.source = Device.fileUrl(file)
            player.play()
            prefetchNext()
            return
        }
        if (nextPlayer && nextPlayer.id === t.id && nextPlayer.validUntil > Date.now() / 1000 + 60) {
            startStream(nextPlayer)
            return
        }
        loading = true
        Engine.call({ op: "player", id: t.id, audioOnly: true, maxAudioKbps: kbps() }, (p, err, kind) => {
            if (!current || current.id !== t.id) return
            loading = false
            if (!p) {
                loadError = Fmt.problem(kind)
                // A track YouTube will not play is skipped, as a radio would.
                if (kind !== "network") skipTimer.restart()
                return
            }
            startStream(p)
        })
    }
    function startStream(p) {
        loading = false
        const url = Streams.prepare(p)
        if (!url) { loadError = qsTr("This song has no stream the phone can play."); return }
        player.source = url
        player.play()
        prefetchNext()
    }
    // Asks for the next song's stream while this one plays, so the next one
    // starts without a gap.
    function prefetchNext() {
        const n = index + 1 < queue.length ? queue[index + 1] : null
        if (!n || offlineFile(n.id)) return
        Engine.call({ op: "player", id: n.id, audioOnly: true, maxAudioKbps: kbps() }, (p) => {
            if (p) nextPlayer = p
        })
    }
    Timer { id: skipTimer; interval: 1500; onTriggered: win.next(true) }

    function toggle() { playing ? player.pause() : player.play() }
    function next(auto) {
        if (queue.length === 0) return
        if (auto && repeat === "one") { player.position = 0; player.play(); return }
        if (index + 1 < queue.length) { index++; loadCurrent(); return }
        if (repeat === "all") { index = 0; loadCurrent(); return }
        if (settings.autoplay && current) {
            // At the end of the queue, keep going with songs like the last.
            const last = current
            Engine.call({ op: "music_radio", id: last.id }, (r) => {
                if (!r) return
                const known = new Set(queue.map(t => t.id))
                const more = r.items.filter(t => !known.has(t.id)).map(slim)
                if (more.length === 0) return
                queue = queue.concat(more)
                index++
                loadCurrent()
            })
        }
    }
    function previous() {
        if (player.position > 3000 || index === 0) { player.position = 0; Session.seeked(0); return }
        index--
        loadCurrent()
    }
    function seek(ms) {
        player.position = ms
        Session.seeked(ms)
    }

    // The library.
    function isLiked(id) { return liked.some(t => t.id === id) }
    function toggleLike(t) {
        if (isLiked(t.id)) liked = liked.filter(x => x.id !== t.id)
        else liked = [slim(t)].concat(liked)
        Store.save("liked", liked)
    }
    function isSaved(list, id) { return list.some(x => x.id === id) }
    function toggleAlbum(a) {
        if (isSaved(albums, a.id)) albums = albums.filter(x => x.id !== a.id)
        else albums = [{ kind: "album", id: a.id, title: a.title, thumb: a.thumb, artistName: a.artistName, year: a.year }].concat(albums)
        Store.save("albums", albums)
    }
    function toggleArtist(a) {
        if (isSaved(artists, a.id)) artists = artists.filter(x => x.id !== a.id)
        else artists = [{ kind: "artist", id: a.id, title: a.title, thumb: a.thumb }].concat(artists)
        Store.save("artists", artists)
    }
    function rememberRecent(t) {
        recent = [slim(t)].concat(recent.filter(x => x.id !== t.id)).slice(0, 50)
        Store.save("recent", recent)
    }

    function createPlaylist(title) {
        const p = { id: "local-" + Date.now(), title: title, items: [] }
        playlists = playlists.concat([p])
        Store.save("playlists", playlists)
        return p.id
    }
    function addToPlaylist(playlistId, track) {
        playlists = playlists.map(p => p.id !== playlistId || p.items.some(x => x.id === track.id) ? p
            : Object.assign({}, p, { items: p.items.concat([slim(track)]) }))
        Store.save("playlists", playlists)
        const p = playlists.find(x => x.id === playlistId)
        toast(qsTr("Added to %1").arg(p ? p.title : ""))
    }
    function removeFromPlaylist(playlistId, id) {
        playlists = playlists.map(p => p.id !== playlistId ? p : Object.assign({}, p, { items: p.items.filter(x => x.id !== id) }))
        Store.save("playlists", playlists)
    }
    function deletePlaylist(playlistId) {
        playlists = playlists.filter(p => p.id !== playlistId)
        Store.save("playlists", playlists)
    }
    function askSave(track) {
        saveSheet.video = track
        saveSheet.open = true
    }

    // Offline: the song's own audio file in the app's private folder, played
    // from there with no connection.
    function keepOffline(tracks) {
        let started = 0
        for (const t of tracks) {
            if (offlineFile(t.id) || Downloads.isActive(t.id)) continue
            started++
            Engine.call({ op: "player", id: t.id, audioOnly: true, maxAudioKbps: kbps() }, (p) => {
                if (p) Downloads.start(t.id, p, Device.dataFolder + "/offline/" + t.id, slim(t))
            })
        }
        if (started > 0) toast(started === 1 ? qsTr("Saving for offline") : qsTr("Saving %1 songs for offline").arg(started))
    }
    function removeOffline(id) {
        const f = offlineFile(id)
        if (f) Device.remove(f)
        offline = offline.filter(x => x.id !== id)
        Store.save("offline", offline)
    }
    Connections {
        target: Downloads
        function onFinished(id, path, meta) {
            win.offline = [Object.assign({}, meta, { path: path, size: Device.fileSize(path) })].concat(win.offline.filter(x => x.id !== id))
            Store.save("offline", win.offline)
        }
        function onFailed(id, message) { win.toast(message) }
    }

    function share(item) { shareTarget = item; sharing = true }
    property var shareTarget: null
    property bool sharing: false
    function linkFor(item) {
        if (!item) return ""
        if (item.kind === "album") return "https://music.youtube.com/browse/" + item.id
        if (item.kind === "artist") return "https://music.youtube.com/channel/" + item.id
        if (item.kind === "mplaylist") return "https://music.youtube.com/playlist?list=" + item.id
        return "https://music.youtube.com/watch?v=" + item.id
    }

    function openAlbum(id) {
        if (!id) return
        nowPlaying.open = false
        win.push(Qt.resolvedUrl("AlbumPage.qml"), { app: win, albumId: id })
    }
    function openArtist(id) {
        if (!id) return
        nowPlaying.open = false
        win.push(Qt.resolvedUrl("ArtistPage.qml"), { app: win, artistId: id })
    }
    function openPlaylist(id) {
        win.push(Qt.resolvedUrl("MusicPlaylistPage.qml"), { app: win, playlistId: id })
    }
    function openLocalPlaylist(id) {
        win.push(Qt.resolvedUrl("TrackListPage.qml"), { app: win, source: "playlist", localId: id })
    }
    function openItem(m) {
        if (m.kind === "track") playTracks([m], 0)
        else if (m.kind === "album") openAlbum(m.id)
        else if (m.kind === "artist") openArtist(m.id)
        else if (m.kind === "mplaylist") openPlaylist(m.id)
    }
    function showActions(track) {
        actions.track = track
        actions.open = true
    }

    MediaPlayer {
        id: player
        audioOutput: AudioOutput {}
        onPlaybackStateChanged: Session.status = playbackState === MediaPlayer.PlayingState ? "Playing"
                                               : playbackState === MediaPlayer.PausedState ? "Paused" : "Stopped"
        onMediaStatusChanged: if (mediaStatus === MediaPlayer.EndOfMedia) win.next(true)
        onPositionChanged: Session.position = player.position
        onErrorOccurred: (code, text) => { if (win.current) win.loadError = qsTr("The song stopped. Try again.") }
    }
    Connections {
        target: Streams
        // An expired address mid-song: fetch again and carry on.
        function onSourceFailed(key, status) {
            if (!win.current) return
            if (++win.refetches > 2) { win.loadError = qsTr("YouTube refused this song. Try again later."); player.stop(); return }
            const at = player.position
            win.nextPlayer = null
            Engine.call({ op: "player", id: win.current.id, audioOnly: true, maxAudioKbps: win.kbps() }, (p) => {
                if (!p) return
                player.source = Streams.prepare(p)
                player.position = at
                player.play()
            })
        }
    }
    Connections {
        target: Session
        function onPlayRequested() { player.play() }
        function onPauseRequested() { player.pause() }
        function onPlayPauseRequested() { win.toggle() }
        function onStopRequested() { player.pause() }
        function onNextRequested() { win.next(false) }
        function onPreviousRequested() { win.previous() }
        function onSeekRequested(offset) { win.seek(Math.max(0, player.position + offset)) }
        function onSetPositionRequested(ms) { win.seek(ms) }
        function onRaiseRequested() { win.raise(); win.requestActivate(); nowPlaying.open = true }
    }

    MiniPlayer {
        id: mini
        z: 5
        app: win
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(8)
        y: parent.height - height - Theme.u(58 + 4 + 8) - Theme.bottomInset - (win.stack.depth > 1 ? -Theme.u(58 + 4) : 0)
        visible: win.current !== null
        onOpenRequested: nowPlaying.open = true
    }

    NowPlaying {
        id: nowPlaying
        z: 10
        anchors.fill: parent
        app: win
    }

    TrackActions {
        id: actions
        z: 15
        anchors.fill: parent
        app: win
    }

    ShareSheet {
        anchors.fill: parent
        z: 20
        open: win.sharing
        title: win.shareTarget ? win.shareTarget.title : ""
        subtitle: win.linkFor(win.shareTarget).replace("https://", "")
        thumbnail: win.shareTarget ? (win.shareTarget.thumb || "") : ""
        apps: [{ name: qsTr("Browser"), icon: win.browserIcon }]
        onClosed: win.sharing = false
        onAppPicked: (i) => { Device.openUrl(win.linkFor(win.shareTarget)); win.sharing = false }
        onCopyPicked: { Device.copy(win.linkFor(win.shareTarget)); win.sharing = false; win.toast(qsTr("Link copied")) }
        onSaveToFilesPicked: {
            win.sharing = false
            if (win.shareTarget && win.shareTarget.kind === "track") win.keepOffline([win.shareTarget])
        }
        onPrintPicked: { win.sharing = false; win.toast(qsTr("No printer is set up")) }
    }

    SaveSheet {
        id: saveSheet
        z: 21
        app: win
    }

    Toast {
        id: toastItem
        z: 30
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height - height - Theme.u(96) - win.playerReserve - Theme.bottomInset
    }

    property url browserIcon
    AppIcon {
        id: browserArt
        key: "browser"
        size: Theme.u(56)
        x: -width * 4
    }

    // WILD_APP_STATE opens a screen at start, for screenshots and tests:
    // search:WORDS, play:ID, nowplaying:ID, lyrics:ID, album:ID, artist:ID,
    // library, settings.
    function startAt(state) {
        const i = state.indexOf(":")
        const what = i < 0 ? state : state.substring(0, i)
        const arg = i < 0 ? "" : state.substring(i + 1)
        const home = win.stack.pages[0]
        if (what === "search") { home.tab = "search"; home.search(arg) }
        else if (what === "play" || what === "nowplaying" || what === "lyrics" || what === "queue") {
            Engine.call({ op: "music_details", id: arg }, (d) => {
                if (!d) return
                if (what === "queue") startRadio(d.track)
                else playTracks([d.track], 0)
                if (what !== "play") nowPlaying.open = true
                if (what === "lyrics" || what === "queue") nowPlaying.panel = what
            })
        }
        else if (what === "album") openAlbum(arg)
        else if (what === "artist") openArtist(arg)
        else if (what === "library") home.tab = "library"
        else if (what === "settings") win.push(Qt.resolvedUrl("SettingsPage.qml"), { app: win }, true)
    }

    Component.onCompleted: {
        Device.markReady()
        if (Device.startState.length > 0) Qt.callLater(startAt, Device.startState)
        browserArt.grabToImage(r => win.browserIcon = r.url, Qt.size(112, 112))
    }
}
