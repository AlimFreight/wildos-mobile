import QtQuick
import QtMultimedia
import Wild.Ui
import Wild.Platform
import Zignal

// The Conversation board: back, who, safety number; messages from the
// bottom up; the composer. Signal's extras (replies, reactions, edits,
// deletes, pictures, voice notes) come from the message sheet and the +.
Item {
    id: page
    property var app
    property Item pageStack
    property string thread

    property var messages: []
    property var info: ({})
    property var images: ({})
    property var pending: []
    // Text shared to the app, waiting in the composer.
    property string draft
    property var replyTo: null
    property var editing: null
    property bool otherTyping: false
    property real lastTypingSent: 0
    property var receipted: ({})
    property string playing

    readonly property bool isGroup: thread.indexOf("g:") === 0
    readonly property string who: app.title(thread)

    function nameOf(sender) {
        if (sender === Signal.account) return qsTr("You")
        return app.title("c:" + sender) || qsTr("Someone")
    }

    function load() {
        const since = Date.now() - 90 * 86400000
        Signal.command({ op: "messages", thread: page.thread, since: since }, function (r) {
            if (!r.messages) return
            page.messages = r.messages
            page.markSeen()
            for (const m of page.messages) page.autoLoad(m)
        })
    }

    function loadInfo() {
        Signal.command({ op: "threads" }, function (r) {
            for (const t of (r.threads || [])) if (t.id === page.thread) page.info = t
        })
    }

    // On screen: start disappearing timers, send read receipts if allowed.
    function markSeen() {
        if (!(Qt.application.state === Qt.ApplicationActive) || Shell.visibleThread !== page.thread) return
        const ids = []
        const done = Object.assign({}, page.receipted)
        for (const m of page.messages) {
            if (m.outgoing) continue
            const k = m.id.sender + "/" + m.id.ts
            if (done[k]) continue
            done[k] = true
            ids.push(m.id)
        }
        page.receipted = done
        if (ids.length > 0)
            Signal.command({ op: "seen", thread: page.thread, messages: ids, receipts: Prefs.readReceipts })
    }

    function key(m, i) { return m.id.sender + "_" + m.id.ts + "_" + i }

    // Pictures load by themselves; Signal's apps do the same.
    function autoLoad(m) {
        if (m.deleted || !m.attachments || m.attachments.length === 0) return
        const a = m.attachments[0]
        if ((a.contentType || "").indexOf("image/") === 0 && (a.size || 0) < 8 * 1024 * 1024) fetch(m, 0, null)
    }

    function fetch(m, index, then) {
        const k = key(m, index)
        if (page.images[k]) { if (then) then(page.images[k]); return }
        const a = m.attachments[index] || {}
        const dest = Signal.scratchPath(k + "_" + (a.fileName || "file"))
        Signal.command({ op: "attachment", message: m.id, index: index, dest: dest }, function (r) {
            if (!r.path) return
            const imgs = Object.assign({}, page.images)
            imgs[k] = r.path
            page.images = imgs
            if (then) then(r.path)
        })
    }

    function openAttachment(m, index) {
        const a = m.attachments[index] || {}
        const ct = a.contentType || ""
        fetch(m, index, function (path) {
            if (ct.indexOf("audio/") === 0) {
                player.source = Shell.fileUrl(path)
                page.playing = path
                player.play()
            } else if (ct.indexOf("video/") === 0) {
                viewer.show(path, true)
            } else if (ct.indexOf("image/") === 0) {
                viewer.show(path, false)
            }
        })
    }

    function send(text) {
        if (page.editing) {
            Signal.command({ op: "edit", thread: page.thread, target: page.editing.id, body: text }, function () { page.load() })
            page.editing = null
            composer.text = ""
            return
        }
        const cmd = { op: "send", thread: page.thread, body: text,
                      attachments: page.pending.map(p => ({ path: p.path, contentType: p.contentType, fileName: p.fileName || "" })) }
        if (page.replyTo) cmd.quote = page.replyTo.id
        const voice = page.pending.filter(p => p.voice === true).map(p => p.path)
        Signal.command(cmd, function (r) {
            if (r.sent) for (const v of voice) Shell.removeVoiceNote(v)
            picker.releaseFiles()
            page.load()
        })
        if (Prefs.typingIndicators && page.lastTypingSent > 0) {
            Signal.command({ op: "typing", thread: page.thread, started: false })
            page.lastTypingSent = 0
        }
        composer.text = ""
        page.pending = []
        page.replyTo = null
    }

    // Typing: say so at most every 10 s while typing, and stop 3 s after the
    // last key, as Signal's apps do. Nothing is sent when it is switched off.
    function typed() {
        if (!Prefs.typingIndicators) return
        const now = Date.now()
        if (now - page.lastTypingSent > 10000) {
            Signal.command({ op: "typing", thread: page.thread, started: true })
            page.lastTypingSent = now
        }
        typingStop.restart()
    }
    Timer {
        id: typingStop
        interval: 3000
        onTriggered: {
            if (page.lastTypingSent > 0) Signal.command({ op: "typing", thread: page.thread, started: false })
            page.lastTypingSent = 0
        }
    }
    Timer {
        id: typingExpire
        interval: 15000
        onTriggered: page.otherTyping = false
    }

    Component.onCompleted: {
        Shell.visibleThread = thread
        if (draft.length > 0) composer.text = draft
        load()
        loadInfo()
    }
    Component.onDestruction: if (Shell.visibleThread === thread) Shell.visibleThread = ""

    Connections {
        target: Signal
        function onMessage(m) { if (m.thread === page.thread) { page.otherTyping = false; page.load() } }
        function onAmended(e) { if (e.thread === page.thread || e.kind === "receipt") page.load() }
        function onExpired(list) { page.load() }
        function onTyping(thread, sender, started) {
            if (thread !== page.thread || !Prefs.typingIndicators) return
            page.otherTyping = started
            if (started) typingExpire.restart()
        }
    }
    Connections {
        target: Qt.application
        function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive) page.markSeen() }
    }

    MediaPlayer {
        id: player
        audioOutput: AudioOutput {}
        onPlaybackStateChanged: if (playbackState === MediaPlayer.StoppedState) page.playing = ""
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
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
            onClicked: page.pageStack.pop()
        }
        Avatar {
            id: avatar
            anchors.left: back.right
            anchors.leftMargin: Theme.u(12)
            anchors.verticalCenter: back.verticalCenter
            name: page.who
            size: 40
            textSize: 16
        }
        Column {
            anchors.left: avatar.right
            anchors.leftMargin: Theme.u(12)
            anchors.right: safety.left
            anchors.rightMargin: Theme.u(12)
            anchors.verticalCenter: back.verticalCenter
            Label {
                width: parent.width
                text: page.who
                size: 17
                weight: 600
                elide: Text.ElideRight
            }
            Label {
                width: parent.width
                text: page.otherTyping ? qsTr("typing")
                    : page.info.timer > 0 ? qsTr("Encrypted end to end, disappearing after %1").arg(page.timerText(page.info.timer))
                    : qsTr("Encrypted end to end")
                size: 13
                color: Theme.textSecondary
                elide: Text.ElideRight
            }
        }
        RoundButton {
            id: safety
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(16)
            y: Theme.u(12)
            visible: !page.isGroup
            icon: "none"
            iconSize: 0
            Icon { anchors.centerIn: parent; name: "shield"; size: 20 }
            Accessible.name: qsTr("Safety number")
            onClicked: page.pageStack.push(page.app.safetyPage, { thread: page.thread, who: page.who })
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.surface2
        }
    }

    function timerText(s) {
        if (s % 604800 === 0) return qsTr("%n week(s)", "", s / 604800)
        if (s % 86400 === 0) return qsTr("%n day(s)", "", s / 86400)
        if (s % 3600 === 0) return qsTr("%n hour(s)", "", s / 3600)
        if (s % 60 === 0) return qsTr("%n minute(s)", "", s / 60)
        return qsTr("%n second(s)", "", s)
    }

    function stamp(i) {
        const m = page.messages[i]
        const older = page.messages[i - 1]
        if (older && m.time - older.time < 3600000) return ""
        const d = new Date(m.time)
        const today = new Date().toDateString() === d.toDateString()
        return (today ? qsTr("Today") : Qt.formatDate(d, "d MMM")) + " " + Qt.formatTime(d, "HH:mm")
    }

    ListView {
        id: list
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: typingRow.top
        clip: true
        // Oldest first; a short conversation sits at the bottom, by the composer.
        topMargin: Theme.u(14)
        bottomMargin: Theme.u(14)
        spacing: Theme.u(8)
        model: page.messages
        // Keep the newest message in view when the typing row or the
        // keyboard takes room, as long as the person had not scrolled up.
        property bool atEnd: true
        onMovementEnded: atEnd = atYEnd
        function settle() {
            topMargin = Math.max(Theme.u(14), height - contentHeight - Theme.u(14))
            if (atEnd) positionViewAtEnd()
        }
        onHeightChanged: Qt.callLater(settle)
        onCountChanged: Qt.callLater(settle)
        onContentHeightChanged: Qt.callLater(settle)
        Stretch { target: list }
        delegate: Item {
            id: row
            required property int index
            required property var modelData
            readonly property string stampText: page.stamp(index)
            width: list.width
            height: content.height

            Column {
                id: content
                width: parent.width
                spacing: Theme.u(4)
                Label {
                    visible: row.stampText.length > 0
                    anchors.horizontalCenter: parent.horizontalCenter
                    topPadding: Theme.u(8)
                    bottomPadding: Theme.u(4)
                    text: row.stampText
                    size: 12
                    color: Theme.textSecondary
                }
                Bubble {
                    x: msg.outgoing ? parent.width - width - Theme.u(14) : Theme.u(14)
                    msg: row.modelData
                    senderName: page.isGroup && !row.modelData.outgoing ? page.nameOf(row.modelData.id.sender) : ""
                    quoteName: row.modelData.quote ? page.nameOf(row.modelData.quote.id.sender) : ""
                    imagePath: page.images[page.key(row.modelData, 0)] || ""
                    maxWidth: (list.width - Theme.u(28)) * 0.76 + Theme.u(32)
                    animateIn: row.index >= page.messages.length - 2
                    onLongPressed: sheet.show(row.modelData)
                    onAttachmentTapped: (i) => page.openAttachment(row.modelData, i)
                }
                Label {
                    visible: row.modelData.outgoing && row.index === page.messages.length - 1 && !row.modelData.deleted
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(18)
                    text: (row.modelData.edited === true ? qsTr("Edited, ") : "")
                        + (row.modelData.read && Prefs.readReceipts ? qsTr("Read") : row.modelData.delivered ? qsTr("Delivered") : qsTr("Sent"))
                    size: 12
                    color: Theme.textSecondary
                }
                Label {
                    visible: row.modelData.edited === true && !(row.modelData.outgoing && row.index === page.messages.length - 1)
                    x: row.modelData.outgoing ? parent.width - width - Theme.u(18) : Theme.u(18)
                    text: qsTr("Edited")
                    size: 12
                    color: Theme.textSecondary
                }
            }
        }
    }

    // The other person typing, under the newest message (Conversation board).
    Item {
        id: typingRow
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: bottomArea.top
        height: typing.visible ? typing.height + Theme.u(8) : 0
        Rectangle {
            id: typing
            visible: page.otherTyping
            x: Theme.u(14)
            width: dots.width + Theme.u(32)
            height: Theme.u(13 * 2 + 7)
            radius: Theme.u(22)
            bottomLeftRadius: Theme.u(8)
            color: Theme.surface2
            Row {
                id: dots
                anchors.centerIn: parent
                spacing: Theme.u(5)
                Repeater {
                    model: 3
                    Rectangle {
                        id: dot
                        required property int index
                        width: Theme.u(7)
                        height: width
                        radius: width / 2
                        color: "#9a9ca2"
                        opacity: 0.5
                        SequentialAnimation on y {
                            running: typing.visible && !Theme.reducedMotion
                            loops: Animation.Infinite
                            PauseAnimation { duration: dot.index * 150 }
                            NumberAnimation { to: -Theme.u(4); duration: 360; easing.type: Easing.InOutQuad }
                            NumberAnimation { to: 0; duration: 360; easing.type: Easing.InOutQuad }
                            PauseAnimation { duration: 480 - dot.index * 150 }
                        }
                    }
                }
            }
        }
    }
    Column {
        id: bottomArea
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.bottomInset + Theme.u(6)

        // What is about to be sent, with a way to take it back.
        Flow {
            x: Theme.u(12)
            width: parent.width - 2 * x
            spacing: Theme.u(8)
            visible: page.pending.length > 0
            bottomPadding: Theme.u(6)
            Repeater {
                model: page.pending
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    width: Theme.u(64)
                    height: width
                    radius: Theme.u(Theme.radiusThumb)
                    color: Theme.surface2
                    clip: true
                    Image {
                        anchors.fill: parent
                        visible: (modelData.contentType || "").indexOf("image/") === 0
                        source: visible ? Shell.fileUrl(modelData.path) : ""
                        fillMode: Image.PreserveAspectCrop
                        sourceSize.width: width * 2
                    }
                    Icon {
                        anchors.centerIn: parent
                        visible: (modelData.contentType || "").indexOf("image/") !== 0
                        name: modelData.voice ? "microphone" : "camera"
                        size: 22
                    }
                    Rectangle {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Theme.u(4)
                        width: Theme.u(22)
                        height: width
                        radius: width / 2
                        color: Qt.rgba(0, 0, 0, 0.6)
                        Icon { anchors.centerIn: parent; name: "close"; size: 14 }
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -Theme.u(10)
                            onClicked: { const p = page.pending.slice(); p.splice(index, 1); page.pending = p }
                        }
                    }
                }
            }
        }

        Composer {
            id: composer
            width: parent.width
            canSend: Signal.state === "ready"
            hasAttachments: page.pending.length > 0
            mode: page.editing ? "edit" : page.replyTo ? "reply" : ""
            modeText: page.editing ? (page.editing.body || "") : page.replyTo ? (page.replyTo.body || qsTr("Attachment")) : ""
            onSend: (text) => page.send(text)
            onAttach: picker.open = true
            onTyped: page.typed()
            onCancelMode: { page.replyTo = null; if (page.editing) composer.text = ""; page.editing = null }
        }
    }

    MessageSheet {
        id: sheet
        anchors.fill: parent
        onReact: (m, emoji) => {
            const mine = (m.reactions || []).some(r => r.sender === Signal.account && r.emoji === emoji)
            Signal.command({ op: mine ? "unreact" : "react", thread: page.thread, target: m.id, emoji: emoji }, function () { page.load() })
        }
        onReply: (m) => { page.editing = null; page.replyTo = m; composer.focusField() }
        onEdit: (m) => { page.replyTo = null; page.editing = m; composer.text = m.body || ""; composer.focusField() }
        onRemove: (m) => Signal.command({ op: "delete", thread: page.thread, target: m.id }, function () { page.load() })
    }

    MediaPicker {
        id: picker
        anchors.fill: parent
        onPicked: (items) => page.pending = page.pending.concat(items)
    }

    // Full screen picture or video.
    Rectangle {
        id: viewer
        anchors.fill: parent
        color: "#000000"
        visible: path.length > 0
        z: 10
        property string path
        property bool video
        function show(p, v) { video = v; path = p; if (v) { vplayer.source = Shell.fileUrl(p); vplayer.play() } }
        function hide() { vplayer.stop(); path = "" }
        onVisibleChanged: visible ? BackHandlers.add(viewer, function () { viewer.hide(); return true }) : BackHandlers.remove(viewer)
        Image {
            anchors.fill: parent
            visible: !viewer.video
            fillMode: Image.PreserveAspectFit
            source: !viewer.video && viewer.path.length > 0 ? Shell.fileUrl(viewer.path) : ""
        }
        MediaPlayer {
            id: vplayer
            audioOutput: AudioOutput {}
            videoOutput: vout
        }
        VideoOutput {
            id: vout
            anchors.fill: parent
            visible: viewer.video
        }
        MouseArea { anchors.fill: parent; onClicked: viewer.hide() }
    }
}
