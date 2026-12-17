import QtQuick
import QtMultimedia
import QtQuick.Effects
import Wild.Ui
import WildReel
import "Fmt.js" as Fmt
import "MediaIcons.js" as MI

// The player and everything about the video being watched, over the page
// stack. Three ways to show it:
//   full   the picture at the top, details and "Up next" under it
//   mini   a small floating picture in a corner, above whatever page is
//          open, that can be dragged to another corner (the iPhone's
//          picture in picture, inside the app until the shell can float a
//          window over other apps; see docs/platform.md)
//   closed nothing
// Fullscreen fills the window with the picture.
Item {
    id: watch
    property var app
    property string mode: "closed"
    property bool fullscreen: false
    property var item: null
    property var details: null
    property var stream: null
    property var queue: []
    property string error
    property string errorKind
    property bool loading: false
    property real resumeAt: 0
    property var segments: []
    property string corner: "br"
    property int refetches: 0

    readonly property bool playing: player.playbackState === MediaPlayer.PlayingState
    readonly property real wideHeight: width * 9 / 16

    visible: mode !== "closed"

    function open(video, list) {
        const same = item && item.id === video.id
        item = video
        queue = list || []
        mode = "full"
        fullscreen = false
        if (same && player.source.toString().length > 0) {
            player.play()
            return
        }
        load(video.at || 0)
    }

    function load(at, again) {
        const id = item.id
        if (!again) refetches = 0
        error = ""
        details = null
        stream = null
        segments = []
        loading = true
        resumeAt = at || 0
        player.stop()
        player.source = ""
        detailsFlick.contentY = 0
        app.remember(item)

        Engine.call({ op: "video", id: id }, (d, err) => {
            if (!item || item.id !== id) return
            if (d) {
                details = d
                if (!item.title) item = Object.assign({}, item, { title: d.title })
            }
        })
        const local = app.downloaded(id)
        if (local && Device.exists(local.path)) {
            loading = false
            stream = { title: local.title, channelName: local.channelName, duration: local.duration, thumb: local.thumb }
            startSource(Device.fileUrl(local.path))
        } else {
            Engine.call({ op: "player", id: id, maxHeight: app.settings.quality, maxAudioKbps: 160 }, (p, err, kind) => {
                if (!item || item.id !== id) return
                loading = false
                if (!p) { error = Fmt.problem(kind); errorKind = kind; return }
                stream = p
                const url = p.live && p.hls ? p.hls : Streams.prepare(p)
                if (!url) { error = qsTr("This video has no stream the phone can play."); return }
                startSource(url)
            })
        }
        if (app.settings.sponsorBlock) fetchSegments(id)
    }

    function startSource(url) {
        player.source = url
        player.play()
        publish()
    }

    function minimise() {
        if (mode === "full") {
            fullscreen = false
            mode = "mini"
        }
    }
    function close() {
        player.stop()
        player.source = ""
        mode = "closed"
        item = null
        Session.status = "Stopped"
    }
    function togglePlay() {
        if (playing) player.pause()
        else player.play()
        controls.poke()
    }
    function seekBy(ms) {
        player.position = Math.max(0, Math.min(player.duration, player.position + ms))
        Session.seeked(player.position)
        controls.poke()
    }

    // SponsorBlock, off unless turned on in Settings: asks for every video
    // whose id hash starts with the same four characters, so the service
    // never learns which video is playing, then skips the segments of the
    // kinds chosen.
    function fetchSegments(id) {
        const prefix = Engine.sha256(id).substring(0, 4)
        const cats = encodeURIComponent(JSON.stringify(app.settings.sponsorCategories))
        const xhr = new XMLHttpRequest()
        xhr.onreadystatechange = () => {
            if (xhr.readyState !== XMLHttpRequest.DONE || xhr.status !== 200 || !item || item.id !== id) return
            try {
                const all = JSON.parse(xhr.responseText)
                const mine = all.find(v => v.videoID === id)
                segments = mine ? mine.segments.map(s => ({ from: s.segment[0] * 1000, to: s.segment[1] * 1000, category: s.category })) : []
            } catch (e) {
                segments = []
            }
        }
        xhr.open("GET", "https://sponsor.ajay.app/api/skipSegments/" + prefix + "?categories=" + cats)
        xhr.send()
    }

    function publish() {
        if (!item) return
        const s = stream || {}
        Session.metadata = {
            id: item.id,
            title: s.title || item.title || "",
            artist: s.channelName || item.channelName || "",
            length: (s.duration || item.duration || 0) * 1000,
            artUrl: s.thumb || item.thumb || ""
        }
        Session.canGoNext = upNext.length > 0
        Session.canGoPrevious = true
    }

    readonly property var upNext: queue.length > 0 ? queue.filter(v => v.id !== (item ? item.id : "")) : (details ? details.related : [])

    function playNext() {
        if (upNext.length === 0) return
        const nextItem = upNext[0]
        if (queue.length > 0) {
            const i = queue.findIndex(v => v.id === item.id)
            open(queue[Math.min(queue.length - 1, i + 1)], queue)
        } else {
            open(nextItem, [])
        }
    }

    MediaPlayer {
        id: player
        videoOutput: video
        audioOutput: AudioOutput { id: audio }
        onPlaybackStateChanged: {
            Session.status = playbackState === MediaPlayer.PlayingState ? "Playing"
                           : playbackState === MediaPlayer.PausedState ? "Paused" : "Stopped"
        }
        onMediaStatusChanged: {
            if (mediaStatus === MediaPlayer.LoadedMedia && watch.resumeAt > 0) {
                position = watch.resumeAt * 1000
                watch.resumeAt = 0
            }
            if (mediaStatus === MediaPlayer.EndOfMedia && watch.queue.length > 0) watch.playNext()
        }
        onErrorOccurred: (code, text) => {
            if (watch.item && !watch.error) watch.error = qsTr("The video stopped. Try again.")
        }
        onPositionChanged: {
            Session.position = player.position
            for (const s of watch.segments) {
                if (player.position >= s.from && player.position < s.to - 500) {
                    player.position = s.to
                    app.toast(qsTr("Skipped a sponsor segment"))
                    break
                }
            }
        }
    }

    // A YouTube address lasts a few hours; when one stops working mid-video
    // the player is fetched again and the video carries on where it was.
    Connections {
        target: Streams
        function onSourceFailed(key, status) {
            if (!watch.item || watch.error || watch.loading) return
            if (++watch.refetches > 2) { watch.error = qsTr("YouTube refused this video. Try again later."); player.stop(); return }
            watch.load(player.position / 1000, true)
        }
    }

    Connections {
        target: Session
        function onPlayRequested() { player.play() }
        function onPauseRequested() { player.pause() }
        function onPlayPauseRequested() { watch.togglePlay() }
        function onStopRequested() { player.pause() }
        function onNextRequested() { watch.playNext() }
        function onPreviousRequested() { player.position = 0 }
        function onSeekRequested(offset) { watch.seekBy(offset) }
        function onSetPositionRequested(ms) { player.position = ms; Session.seeked(ms) }
        function onRaiseRequested() { if (watch.mode === "mini") watch.mode = "full" }
    }

    // Leaving the app keeps the sound going (the setting is on by default),
    // as a phone's music would; the picture stops being drawn.
    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state !== Qt.ApplicationActive && !app.settings.background && watch.playing)
                player.pause()
        }
    }

    Component.onCompleted: BackHandlers.add(watch, () => {
        if (fullscreen) { fullscreen = false; return true }
        if (mode === "full") { minimise(); return true }
        return false
    })
    Component.onDestruction: BackHandlers.remove(watch)

    // Behind the details: the page the video was opened from shows through
    // only when minimised.
    Rectangle {
        id: sheet
        anchors.fill: parent
        color: Theme.bgPage
        opacity: watch.mode === "full" ? 1 : 0
        visible: opacity > 0
        y: watch.mode === "full" ? 0 : Theme.u(60)
        Behavior on opacity { NumberAnimation { duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        Behavior on y { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
        MouseArea { anchors.fill: parent }

        Flickable {
            id: detailsFlick
            anchors.fill: parent
            anchors.topMargin: Theme.topInset + watch.wideHeight
            contentHeight: detailsColumn.height + Theme.u(40)
            clip: true
            Stretch { target: detailsFlick }

            Column {
                id: detailsColumn
                x: Theme.u(16)
                width: parent.width - 2 * x
                spacing: Theme.u(14)

                Item { width: 1; height: Theme.u(2) }

                Label {
                    width: parent.width
                    text: watch.details ? watch.details.title : (watch.item ? watch.item.title || "" : "")
                    size: 20
                    weight: 600
                    wrapMode: Text.WordWrap
                    lineHeight: Theme.u(25)
                    lineHeightMode: Text.FixedHeight
                }
                Label {
                    width: parent.width
                    visible: text.length > 0
                    text: watch.details ? Fmt.join([Fmt.views(watch.details.views), watch.details.publishedText || Fmt.ago(watch.details.published)]) : ""
                    size: 14
                    color: Theme.textSecondary
                }

                // Channel and Subscribe.
                Item {
                    width: parent.width
                    height: Theme.u(48)
                    readonly property var ch: watch.details ? watch.details.channel
                        : (watch.item ? { id: watch.item.channelId, title: watch.item.channelName, thumb: "" } : null)
                    visible: ch !== null && !!ch.id
                    Cover {
                        id: avatar
                        width: Theme.u(40)
                        height: width
                        round: true
                        anchors.verticalCenter: parent.verticalCenter
                        source: parent.ch ? parent.ch.thumb || "" : ""
                    }
                    Column {
                        anchors.left: avatar.right
                        anchors.leftMargin: Theme.u(12)
                        anchors.right: subButton.left
                        anchors.rightMargin: Theme.u(12)
                        anchors.verticalCenter: parent.verticalCenter
                        Label {
                            width: parent.width
                            text: parent.parent.ch ? parent.parent.ch.title || "" : ""
                            size: 16
                            weight: 600
                            elide: Text.ElideRight
                        }
                        Label {
                            width: parent.width
                            visible: text.length > 0
                            text: parent.parent.ch ? Fmt.subscribers(parent.parent.ch.subscribers) : ""
                            size: 13
                            color: Theme.textSecondary
                        }
                    }
                    Pressable {
                        anchors.left: parent.left
                        anchors.right: subButton.left
                        height: parent.height
                        radius: Theme.u(14)
                        onClicked: if (parent.ch) app.openChannel(parent.ch.id, parent.ch.title)
                    }
                    Button {
                        id: subButton
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        size: "small"
                        style: parent.ch && app.isSubscribed(parent.ch.id) ? "secondary" : "light"
                        text: parent.ch && app.isSubscribed(parent.ch.id) ? qsTr("Subscribed") : qsTr("Subscribe")
                        onClicked: app.toggleSubscription(parent.ch)
                    }
                }

                // Save, Download, Share, Listen: the App info board's tiles.
                Row {
                    width: parent.width
                    spacing: Theme.u(8)
                    readonly property real tileWidth: (width - 3 * spacing) / 4
                    ActionTile {
                        width: parent.tileWidth
                        text: qsTr("Save")
                        icon: "plus"
                        onClicked: app.askSave(watch.item)
                    }
                    ActionTile {
                        width: parent.tileWidth
                        readonly property var saved: app.downloaded(watch.item ? watch.item.id : "")
                        readonly property bool busy: Downloads.active.some(d => watch.item && d.id === watch.item.id)
                        text: saved ? qsTr("Saved") : busy ? qsTr("Saving") : qsTr("Download")
                        icon: saved ? "check" : "download"
                        onClicked: if (!saved) app.download(Object.assign({}, watch.item, watch.stream ? { title: watch.stream.title } : {}))
                    }
                    ActionTile {
                        width: parent.tileWidth
                        text: qsTr("Share")
                        icon: "link"
                        onClicked: app.share(Object.assign({}, watch.item, { at: 0 }))
                    }
                    ActionTile {
                        width: parent.tileWidth
                        text: qsTr("Open")
                        icon: "open"
                        onClicked: Device.openUrl(app.linkFor(watch.item))
                    }
                }

                // Description, three lines until tapped.
                Rectangle {
                    width: parent.width
                    visible: watch.details && watch.details.description.length > 0
                    height: (expanded ? fullDesc.height : shortDesc.height) + Theme.u(28)
                    radius: Theme.u(Theme.radiusCard)
                    color: Theme.surface1
                    border.color: Theme.borderSubtle
                    border.width: 1
                    property bool expanded: false
                    // Three lines until tapped; then all of it, selectable.
                    Label {
                        id: shortDesc
                        visible: !parent.expanded
                        x: Theme.u(16)
                        y: Theme.u(14)
                        width: parent.width - 2 * x
                        text: watch.details ? watch.details.description : ""
                        size: 14
                        color: Theme.textCardBody
                        wrapMode: Text.WordWrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }
                    SelectableText {
                        id: fullDesc
                        visible: parent.expanded
                        x: Theme.u(16)
                        y: Theme.u(14)
                        width: parent.width - 2 * x
                        text: watch.details ? watch.details.description : ""
                        size: 14
                        color: Theme.textCardBody
                        wrapMode: Text.WordWrap
                    }
                    Pressable {
                        anchors.fill: parent
                        radius: parent.radius
                        visible: !parent.expanded
                        onClicked: parent.expanded = true
                    }
                }

                // Chapters jump the video.
                Column {
                    width: parent.width
                    visible: watch.details && watch.details.chapters.length > 0
                    spacing: Theme.u(8)
                    SectionHeader { text: qsTr("Chapters") }
                    ListGroup {
                        width: parent.width
                        Repeater {
                            model: watch.details ? watch.details.chapters : []
                            delegate: ListRow {
                                required property var modelData
                                title: modelData.title
                                value: Fmt.duration(modelData.at)
                                chevron: false
                                titleWeight: 400
                                onClicked: { player.position = modelData.at * 1000; player.play() }
                            }
                        }
                    }
                }

                SectionHeader {
                    visible: watch.upNext.length > 0
                    text: watch.queue.length > 0 ? qsTr("Next in this list") : qsTr("Up next")
                }
                Column {
                    width: parent.width
                    Repeater {
                        model: watch.upNext.slice(0, 30)
                        delegate: MediaRow {
                            required property var modelData
                            width: parent.width
                            wide: true
                            thumb: modelData.thumb
                            title: modelData.title
                            subtitle: modelData.channelName || ""
                            detail: Fmt.join([Fmt.views(modelData.views), modelData.publishedText || ""])
                            badge: modelData.live ? qsTr("LIVE") : Fmt.duration(modelData.duration)
                            onClicked: watch.open(modelData, watch.queue)
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        id: frameMask
        width: frame.width
        height: frame.height
        radius: frame.radius
        visible: false
        layer.enabled: true
    }

    // The picture. Its frame moves between the three ways of showing it.
    Rectangle {
        id: frame
        readonly property real miniW: Theme.u(176)
        readonly property real miniH: Theme.u(99)
        readonly property real margin: Theme.u(12)
        readonly property real bottomEdge: watch.height - Theme.bottomInset - Theme.u(58 + 17) - margin
        readonly property real cx: watch.corner[1] === "r" ? watch.width - miniW - margin : margin
        readonly property real cy: watch.corner[0] === "b" ? bottomEdge - miniH : Theme.topInset + margin

        x: watch.fullscreen ? 0 : watch.mode === "mini" ? (dragArea.drag.active ? x : cx) : 0
        y: watch.fullscreen ? 0 : watch.mode === "mini" ? (dragArea.drag.active ? y : cy) : Theme.topInset
        width: watch.fullscreen ? watch.width : watch.mode === "mini" ? miniW : watch.width
        height: watch.fullscreen ? watch.height : watch.mode === "mini" ? miniH : watch.wideHeight
        radius: watch.mode === "mini" ? Theme.u(14) : 0
        color: "black"
        clip: true
        // Rounded corners for the floating window only; the full-size picture
        // is square and skips the extra pass.
        layer.enabled: watch.mode === "mini"
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: frameMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }
        border.color: watch.mode === "mini" ? Theme.border : "transparent"
        border.width: 1

        Behavior on x { enabled: (!dragArea.drag.active) && !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
        Behavior on y { enabled: (!dragArea.drag.active) && !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
        Behavior on width { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
        Behavior on height { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }

        VideoOutput {
            id: video
            anchors.fill: parent
            fillMode: VideoOutput.PreserveAspectFit
        }

        Captions {
            anchors.fill: video
            visible: watch.mode !== "mini"
            tracks: watch.stream && watch.stream.subtitles ? watch.stream.subtitles : []
            position: player.position
        }

        Cover {
            anchors.fill: parent
            corner: frame.radius
            source: watch.item ? watch.item.thumb || "" : ""
            visible: player.mediaStatus !== MediaPlayer.BufferedMedia && player.mediaStatus !== MediaPlayer.BufferingMedia
                     && player.playbackState !== MediaPlayer.PlayingState && player.position === 0
        }

        Spinner {
            anchors.centerIn: parent
            running: !watch.error && (watch.loading || player.mediaStatus === MediaPlayer.LoadingMedia
                     || player.mediaStatus === MediaPlayer.StalledMedia || player.mediaStatus === MediaPlayer.BufferingMedia)
        }

        Column {
            visible: watch.error.length > 0 && watch.mode !== "mini"
            anchors.centerIn: parent
            width: parent.width - Theme.u(48)
            spacing: Theme.u(12)
            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: watch.error
                size: 15
                wrapMode: Text.WordWrap
            }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: watch.errorKind !== "age" && watch.errorKind !== "region" && watch.errorKind !== "paid"
                text: qsTr("Try again")
                style: "secondary"
                size: "small"
                onClicked: watch.load(player.position / 1000)
            }
        }

        // Full and fullscreen controls: tap to show, they hide after three
        // seconds of playing.
        Item {
            id: controls
            anchors.fill: parent
            visible: watch.mode === "full"
            property bool shown: true
            function poke() { shown = true; hideTimer.restart() }
            Timer { id: hideTimer; interval: 3000; onTriggered: if (watch.playing) controls.shown = false }

            MouseArea {
                anchors.fill: parent
                onClicked: controls.shown ? controls.shown = false : controls.poke()
                onDoubleClicked: (m) => watch.seekBy(m.x > width / 2 ? 10000 : -10000)
            }

            Rectangle {
                anchors.fill: parent
                color: Qt.rgba(0, 0, 0, 0.38)
                opacity: controls.shown && !watch.error ? 1 : 0
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }

                IconButton {
                    x: Theme.u(8)
                    y: Theme.u(watch.fullscreen ? 8 : 4) + (watch.fullscreen ? Theme.topInset : 0)
                    name: "chevronDown"
                    label: qsTr("Minimise")
                    onClicked: watch.fullscreen ? watch.fullscreen = false : watch.minimise()
                }
                IconButton {
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(8)
                    y: Theme.u(watch.fullscreen ? 8 : 4) + (watch.fullscreen ? Theme.topInset : 0)
                    path: MI.pip
                    label: qsTr("Picture in picture")
                    onClicked: watch.minimise()
                }

                Row {
                    anchors.centerIn: parent
                    spacing: Theme.u(28)
                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        path: MI.previous
                        filled: true
                        label: qsTr("Start again")
                        onClicked: { player.position = 0; Session.seeked(0) }
                    }
                    Rectangle {
                        width: Theme.u(60)
                        height: width
                        radius: width / 2
                        color: Qt.rgba(0, 0, 0, 0.45)
                        Icon {
                            anchors.centerIn: parent
                            path: watch.playing ? MI.pause : MI.play
                            filled: true
                            size: 30
                        }
                        Pressable {
                            anchors.fill: parent
                            radius: width / 2
                            onClicked: watch.togglePlay()
                        }
                        Accessible.role: Accessible.Button
                        Accessible.name: watch.playing ? qsTr("Pause") : qsTr("Play")
                    }
                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        path: MI.next
                        filled: true
                        label: qsTr("Next")
                        enabled: watch.upNext.length > 0
                        onClicked: watch.playNext()
                    }
                }

                Item {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: watch.fullscreen ? Theme.u(16) + Theme.bottomInset : 0
                    height: Theme.u(44)
                    Label {
                        id: timeLabel
                        x: Theme.u(14)
                        anchors.verticalCenter: parent.verticalCenter
                        text: Fmt.duration(player.position / 1000) + " / " + Fmt.duration(player.duration / 1000)
                        size: 12
                        weight: 600
                    }
                    Slider {
                        anchors.left: timeLabel.right
                        anchors.leftMargin: Theme.u(12)
                        anchors.right: fsButton.left
                        anchors.verticalCenter: parent.verticalCenter
                        from: 0
                        to: Math.max(1, player.duration)
                        value: player.position
                        onMoved: (v) => controls.poke()
                        onReleased: (v) => { player.position = v; Session.seeked(v) }
                    }
                    IconButton {
                        id: fsButton
                        anchors.right: parent.right
                        anchors.rightMargin: Theme.u(4)
                        anchors.verticalCenter: parent.verticalCenter
                        path: MI.fullscreen
                        label: qsTr("Full screen")
                        iconSize: 20
                        onClicked: watch.fullscreen = !watch.fullscreen
                    }
                }
            }
        }

        // The floating window: drag it to any corner, tap it to open the
        // video again, or close it.
        MouseArea {
            id: dragArea
            anchors.fill: parent
            visible: watch.mode === "mini"
            drag.target: frame
            drag.minimumX: 0
            drag.maximumX: watch.width - frame.width
            drag.minimumY: Theme.topInset
            drag.maximumY: frame.bottomEdge - frame.height
            onClicked: watch.mode = "full"
            onReleased: {
                if (!drag.active) return
                const right = frame.x + frame.width / 2 > watch.width / 2
                const bottom = frame.y + frame.height / 2 > watch.height / 2
                watch.corner = (bottom ? "b" : "t") + (right ? "r" : "l")
            }
        }
        Row {
            visible: watch.mode === "mini"
            anchors.right: parent.right
            anchors.top: parent.top
            Rectangle {
                width: Theme.u(36); height: width; radius: width / 2
                color: Qt.rgba(0, 0, 0, 0.5)
                Icon { anchors.centerIn: parent; path: watch.playing ? MI.pause : MI.play; filled: true; size: 16 }
                MouseArea { anchors.fill: parent; anchors.margins: -Theme.u(4); onClicked: watch.togglePlay() }
                Accessible.role: Accessible.Button
                Accessible.name: watch.playing ? qsTr("Pause") : qsTr("Play")
            }
            Rectangle {
                width: Theme.u(36); height: width; radius: width / 2
                color: Qt.rgba(0, 0, 0, 0.5)
                Icon { anchors.centerIn: parent; name: "close"; size: 14; }
                MouseArea { anchors.fill: parent; anchors.margins: -Theme.u(4); onClicked: watch.close() }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Close")
            }
        }
    }
}
