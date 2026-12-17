import QtQuick
import Wild.Ui
import WildReel
import "Fmt.js" as Fmt
import "MediaIcons.js" as MI

// Search: videos, channels and playlists. Suggestions come as you type; a
// pasted YouTube link opens what it points to. Recent searches stay on the
// phone and can be cleared.
Item {
    id: search
    property var app
    property bool active: false
    property var results: []
    property var suggestions: []
    property string next
    property string corrected
    property bool loading: false
    property bool searched: false
    property string error
    property var recent: Store.load("recent-searches", [])

    function run(text) {
        text = text.trim()
        if (text.length === 0) return
        if (fieldRef) fieldRef.input.focus = false
        Qt.inputMethod.hide()
        suggestions = []
        if (/^(https?:\/\/)?((www|m|music)\.)?(youtube\.com|youtu\.be)\//.test(text)) {
            Engine.call({ op: "resolve", q: text }, (t, err, kind) => {
                if (!t) { app.toast(Fmt.problem(kind)); return }
                if (t.kind === "video") app.watchVideo({ kind: "video", id: t.id, title: "", at: t.start }, [])
                else if (t.kind === "channel") app.openChannel(t.id, "")
                else app.openPlaylist(t.id, "")
            })
            return
        }
        recent = [text].concat(recent.filter(r => r !== text)).slice(0, 12)
        Store.save("recent-searches", recent)
        loading = true
        searched = true
        error = ""
        results = []
        next = ""
        Engine.call({ op: "search", q: text }, (r, err, kind) => {
            loading = false
            if (!r) { error = Fmt.problem(kind); return }
            results = r.items
            next = r.next || ""
            corrected = r.corrected || ""
            list.positionViewAtBeginning()
        })
    }

    function more() {
        if (!next || loading) return
        const token = next
        next = ""
        Engine.call({ op: "more", next: token }, (r) => {
            if (!r) return
            results = results.concat(r.items)
            next = r.next || ""
        })
    }

    Timer {
        id: suggestTimer
        interval: 250
        onTriggered: {
            if (!search.fieldRef) return
            const q = search.fieldRef.text.trim()
            if (q.length < 2 || q.startsWith("http")) { search.suggestions = []; return }
            Engine.call({ op: "suggest", q: q }, (s) => {
                if (s && search.fieldRef.text.trim() === q && search.fieldRef.input.activeFocus) search.suggestions = s.slice(0, 8)
            })
        }
    }

    ScrollList {
        id: list
        anchors.fill: parent
        bottomMargin: Theme.u(24) + search.app.playerReserve
        model: search.suggestions.length > 0 ? [] : search.results
        onContentYChanged: if (contentY + height > contentHeight - Theme.u(800)) search.more()
        header: Column {
            width: list.width
            LargeHeader { width: parent.width; title: qsTr("Search") }
            SearchField {
                id: field
                x: Theme.u(16)
                width: parent.width - 2 * x
                placeholder: qsTr("Videos, channels or a link")
                onAccepted: search.run(text)
                onTextChanged: suggestTimer.restart()
                Component.onCompleted: search.fieldRef = field
            }
            Item { width: 1; height: Theme.u(12) }
            Label {
                x: Theme.u(22)
                visible: search.corrected.length > 0 && search.suggestions.length === 0
                text: qsTr("Showing results for %1").arg(search.corrected)
                size: 14
                color: Theme.textSecondary
                bottomPadding: Theme.u(8)
            }
            // Suggestions while typing, else recent searches before the first.
            Repeater {
                model: search.suggestions.length > 0 ? search.suggestions
                     : (!search.searched ? search.recent : [])
                delegate: Item {
                    required property var modelData
                    x: Theme.u(16)
                    width: list.width - 2 * x
                    height: Theme.u(48)
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        path: search.suggestions.length > 0 ? Icons.search : MI.history
                        size: 20
                        color: Theme.textSecondary
                    }
                    Label {
                        x: Theme.u(36)
                        width: parent.width - x
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData
                        size: 16
                        elide: Text.ElideRight
                    }
                    Pressable {
                        anchors.fill: parent
                        radius: Theme.u(14)
                        onClicked: { field.text = modelData; search.run(modelData) }
                    }
                }
            }
            Item {
                x: Theme.u(16)
                width: list.width - 2 * x
                height: Theme.u(44)
                visible: !search.searched && search.suggestions.length === 0 && search.recent.length > 0
                Label {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Clear recent searches")
                    size: 14
                    weight: 600
                    color: Theme.accent
                }
                Pressable {
                    anchors.fill: parent
                    onClicked: { search.recent = []; Store.save("recent-searches", []) }
                }
            }
        }
        delegate: Item {
            id: cell
            required property var modelData
            width: list.width
            height: row.height
            MediaRow {
                id: row
                width: parent.width
                inset: Theme.u(16)
                wide: cell.modelData.kind !== "channel"
                round: cell.modelData.kind === "channel"
                coverSize: cell.modelData.kind === "channel" ? 64 : 148
                thumb: cell.modelData.thumb || ""
                title: cell.modelData.title
                subtitle: cell.modelData.kind === "channel" ? Fmt.subscribers(cell.modelData.subscribers)
                        : cell.modelData.kind === "playlist" ? Fmt.join([qsTr("Playlist"), cell.modelData.channelName])
                        : cell.modelData.channelName || ""
                detail: cell.modelData.kind === "video" ? Fmt.join([Fmt.views(cell.modelData.views), cell.modelData.publishedText])
                      : cell.modelData.kind === "playlist" && cell.modelData.count ? Fmt.n(cell.modelData.count, qsTr("%1 video"), qsTr("%1 videos")) : ""
                badge: cell.modelData.kind === "video" ? (cell.modelData.live ? qsTr("LIVE") : Fmt.duration(cell.modelData.duration))
                     : cell.modelData.kind === "playlist" ? qsTr("Playlist") : ""
                onClicked: {
                    const m = cell.modelData
                    if (m.kind === "video") search.app.watchVideo(m, [])
                    else if (m.kind === "channel") search.app.openChannel(m.id, m.title)
                    else search.app.openPlaylist(m.id, m.title)
                }
                onPressAndHold: if (cell.modelData.kind === "video") search.app.askSave(cell.modelData)
            }
        }
    }
    property var fieldRef

    StateView {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.4
        width: parent.width - Theme.u(64)
        visible: search.loading || search.error.length > 0 || (search.searched && search.results.length === 0)
        loading: search.loading
        icon: search.error.length > 0 ? "warning" : "search"
        title: search.error.length > 0 ? qsTr("Could not search") : qsTr("No results")
        body: search.error
        actionText: search.error.length > 0 ? qsTr("Try again") : ""
        onAction: search.run(search.fieldRef.text)
    }
}
