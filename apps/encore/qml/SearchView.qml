import QtQuick
import Wild.Ui
import WildEncore
import "Fmt.js" as Fmt
import "MediaIcons.js" as MI

// Search YouTube Music: everything, or only songs, albums, artists or
// playlists. Suggestions while typing; a pasted music.youtube.com link
// opens what it points to.
Item {
    id: search
    property var app
    property string filter: "all"
    property string query
    property var results: []
    property var suggestions: []
    property string next
    property bool loading: false
    property string error
    property var fieldRef

    function run(text) {
        text = text.trim()
        if (text.length === 0) return
        if (fieldRef) fieldRef.input.focus = false
        Qt.inputMethod.hide()
        suggestions = []
        if (/^(https?:\/\/)?((www|m|music)\.)?(youtube\.com|youtu\.be)\//.test(text)) {
            Engine.call({ op: "resolve", q: text }, (t, err, kind) => {
                if (!t) { app.toast(Fmt.problem(kind)); return }
                if (t.kind === "video") app.playTracks([{ kind: "track", id: t.id, title: "" }], 0)
                else if (t.kind === "album") app.openAlbum(t.id)
                else if (t.kind === "channel") app.openArtist(t.id)
                else app.openPlaylist(t.id)
            })
            return
        }
        query = text
        loading = true
        error = ""
        results = []
        next = ""
        const f = filter
        Engine.call({ op: "music_search", q: text, filter: f }, (r, err, kind) => {
            if (f !== filter || text !== query) return
            loading = false
            if (!r) { error = Fmt.problem(kind); return }
            results = r.items
            next = r.next || ""
        })
    }
    onFilterChanged: if (query.length > 0) run(query)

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
            Engine.call({ op: "music_suggest", q: q }, (s) => {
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
                placeholder: qsTr("Songs, albums, artists")
                onAccepted: search.run(text)
                onTextChanged: suggestTimer.restart()
                Component.onCompleted: search.fieldRef = field
            }
            Item { width: 1; height: Theme.u(12) }
            SegmentedControl {
                x: Theme.u(16)
                width: parent.width - 2 * x
                segmentHeight: Theme.u(40)
                visible: search.suggestions.length === 0
                options: [["all", qsTr("All")], ["tracks", qsTr("Songs")], ["albums", qsTr("Albums")],
                          ["artists", qsTr("Artists")], ["playlists", qsTr("Lists")]]
                current: search.filter
                onPicked: (v) => search.filter = v
            }
            Item { width: 1; height: Theme.u(12) }
            Repeater {
                model: search.suggestions
                delegate: Item {
                    required property var modelData
                    x: Theme.u(16)
                    width: list.width - 2 * x
                    height: Theme.u(48)
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "search"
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
        }
        delegate: TrackRow {
            required property var modelData
            required property int index
            width: list.width
            inset: Theme.u(16)
            item: modelData
            app: search.app
            onClicked: {
                if (modelData.kind === "track") {
                    const tracks = search.results.filter(r => r.kind === "track")
                    search.app.playTracks(tracks, tracks.findIndex(t => t.id === modelData.id))
                } else {
                    search.app.openItem(modelData)
                }
            }
        }
    }

    StateView {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.45
        width: parent.width - Theme.u(64)
        visible: search.loading || search.error.length > 0 || (search.query.length > 0 && search.results.length === 0 && search.suggestions.length === 0)
        loading: search.loading
        icon: search.error.length > 0 ? "warning" : "search"
        title: search.error.length > 0 ? qsTr("Could not search") : qsTr("No results")
        body: search.error
        actionText: search.error.length > 0 ? qsTr("Try again") : ""
        onAction: search.run(search.query)
    }
}
