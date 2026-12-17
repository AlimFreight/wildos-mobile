import QtQuick
import Wild.Ui
import WildEncore
import "Fmt.js" as Fmt
import "MediaIcons.js" as MI

// The full player: rises over everything from the mini player. The cover
// takes the top; Lyrics and Up next slide over it in its place. Drag down
// or Back to close.
Item {
    id: np
    property var app
    property bool open: false
    property string panel: ""
    property string lyrics
    property string lyricsFooter
    property string lyricsFor
    property bool lyricsLoading: false

    visible: open || body.y < height

    readonly property bool takesBack: open
    onTakesBackChanged: takesBack ? BackHandlers.add(np, () => {
        if (panel.length > 0) { panel = ""; return true }
        open = false
        return true
    }) : BackHandlers.remove(np)
    Component.onDestruction: BackHandlers.remove(np)

    function loadLyrics() {
        const t = app.current
        if (!t || lyricsFor === t.id) return
        lyricsFor = t.id
        lyrics = ""
        lyricsFooter = ""
        lyricsLoading = true
        Engine.call({ op: "music_details", id: t.id }, (d) => {
            if (!app.current || app.current.id !== t.id) return
            if (!d || !d.lyricsId) { lyricsLoading = false; return }
            Engine.call({ op: "music_lyrics", id: d.lyricsId }, (l) => {
                if (!app.current || app.current.id !== t.id) return
                lyricsLoading = false
                if (l) { lyrics = l.body; lyricsFooter = l.footer }
            })
        })
    }
    onPanelChanged: if (panel === "lyrics") loadLyrics()
    Connections {
        target: np.app
        function onCurrentChanged() { if (np.panel === "lyrics") np.loadLyrics() }
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: np.open ? 0.5 * (1 - Math.max(0, body.y) / np.height) : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
    }

    Rectangle {
        id: body
        width: parent.width
        height: parent.height
        y: np.open ? Math.max(0, drag.offset) : parent.height
        color: Theme.bgSheet
        radius: Theme.u(Theme.radiusSheet)
        Behavior on y {
            enabled: (!drag.active) && !Theme.reducedMotion
            SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 }
        }
        MouseArea { anchors.fill: parent }

        // Grabber and the drag-down handle across the top.
        Item {
            id: top
            width: parent.width
            height: Theme.topInset + Theme.u(52)
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Theme.topInset + Theme.u(6)
                width: Theme.u(40)
                height: Theme.u(5)
                radius: Theme.u(3)
                color: Theme.skeleton
            }
            IconButton {
                x: Theme.u(12)
                y: Theme.topInset + Theme.u(8)
                name: "chevronDown"
                label: qsTr("Close the player")
                onClicked: np.open = false
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Theme.topInset + Theme.u(22)
                text: np.panel === "lyrics" ? qsTr("Lyrics") : np.panel === "queue" ? qsTr("Up next") : qsTr("Now playing")
                size: 13
                weight: 600
                color: Theme.textSecondary
            }
            IconButton {
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(12)
                y: Theme.topInset + Theme.u(8)
                path: MI.more
                stroke: 3
                label: qsTr("More")
                enabled: np.app.current !== null
                onClicked: np.app.showActions(np.app.current)
            }
            MouseArea {
                id: drag
                property real startY: 0
                property real offset: 0
                property bool active: false
                anchors.fill: parent
                anchors.leftMargin: Theme.u(60)
                anchors.rightMargin: Theme.u(60)
                preventStealing: true
                onPressed: (m) => { startY = mapToItem(np, m.x, m.y).y; active = true }
                onPositionChanged: (m) => { offset = Math.max(0, mapToItem(np, m.x, m.y).y - startY) }
                onReleased: { active = false; if (offset > Theme.u(120)) np.open = false; offset = 0 }
                onCanceled: { active = false; offset = 0 }
            }
        }

        // Cover, or a panel in its place.
        Item {
            id: stage
            anchors.top: top.bottom
            anchors.topMargin: Theme.u(8)
            x: Theme.u(32)
            width: parent.width - 2 * x
            anchors.bottom: controlsArea.top
            anchors.bottomMargin: Theme.u(16)

            Cover {
                anchors.centerIn: parent
                width: Math.min(parent.width, parent.height)
                height: width
                corner: Theme.u(Theme.radiusCard)
                source: np.app.current ? (np.app.current.thumb || "").replace(/=w\d+-h\d+/, "=w544-h544") : ""
                opacity: np.panel === "" ? 1 : 0
                scale: np.app.playing || np.panel !== "" ? 1 : 0.9
                Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
                Behavior on scale { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtBounce.spring; damping: Theme.qtBounce.damping; epsilon: 0.001 } }
            }

            Flickable {
                id: lyricsFlick
                anchors.fill: parent
                visible: np.panel === "lyrics"
                contentHeight: lyricsColumn.height
                clip: true
                Stretch { target: lyricsFlick }
                Column {
                    id: lyricsColumn
                    width: parent.width
                    spacing: Theme.u(14)
                    Spinner { anchors.horizontalCenter: parent.horizontalCenter; running: np.lyricsLoading }
                    SelectableText {
                        width: parent.width
                        visible: np.lyrics.length > 0
                        text: np.lyrics
                        size: 20
                        weight: 600
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        width: parent.width
                        visible: !np.lyricsLoading && np.lyrics.length === 0
                        topPadding: Theme.u(60)
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("No lyrics for this song")
                        size: 16
                        color: Theme.textSecondary
                    }
                    Label {
                        width: parent.width
                        visible: np.lyricsFooter.length > 0
                        text: np.lyricsFooter
                        size: 13
                        color: Theme.textSecondary
                        wrapMode: Text.WordWrap
                    }
                }
            }

            ListView {
                id: queueList
                anchors.fill: parent
                visible: np.panel === "queue"
                clip: true
                model: np.app.queue
                Stretch { target: queueList }
                delegate: TrackRow {
                    required property var modelData
                    required property int index
                    width: queueList.width
                    item: modelData
                    app: np.app
                    dimmed: index < np.app.index
                    onClicked: np.app.jump(index)
                    IconButton {
                        visible: index !== np.app.index
                        name: "close"
                        iconSize: 16
                        label: qsTr("Remove from the queue")
                        onClicked: np.app.removeFromQueue(index)
                    }
                }
                onVisibleChanged: if (visible) positionViewAtIndex(Math.max(0, np.app.index), ListView.Beginning)
            }
        }

        Column {
            id: controlsArea
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.u(20) + Theme.bottomInset
            x: Theme.u(28)
            width: parent.width - 2 * x
            spacing: Theme.u(10)

            Item {
                width: parent.width
                height: Theme.u(56)
                Column {
                    anchors.left: parent.left
                    anchors.right: likeButton.left
                    anchors.rightMargin: Theme.u(8)
                    anchors.verticalCenter: parent.verticalCenter
                    Label {
                        width: parent.width
                        text: np.app.current ? np.app.current.title : ""
                        size: 22
                        weight: 600
                        elide: Text.ElideRight
                    }
                    Label {
                        width: parent.width
                        text: np.app.loadError.length > 0 ? np.app.loadError : (np.app.current ? np.app.current.artistName : "")
                        size: 16
                        color: np.app.loadError.length > 0 ? Theme.textDestructive : Theme.accent
                        elide: Text.ElideRight
                        Pressable {
                            anchors.fill: parent
                            enabled: np.app.current && !!np.app.current.artistId
                            onClicked: np.app.openArtist(np.app.current.artistId)
                        }
                    }
                }
                IconButton {
                    id: likeButton
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property bool on: np.app.current !== null && np.app.isLiked(np.app.current.id)
                    path: MI.heart
                    filled: on
                    color: on ? Theme.accent : Theme.textPrimary
                    label: on ? qsTr("Unlike") : qsTr("Like")
                    onClicked: np.app.toggleLike(np.app.current)
                }
            }

            Slider {
                width: parent.width
                from: 0
                to: Math.max(1, np.app.duration)
                value: np.app.position
                onReleased: (v) => np.app.seek(v)
            }
            Item {
                width: parent.width
                height: Theme.u(16)
                Label { text: Fmt.duration(np.app.position / 1000); size: 12; weight: 600; color: Theme.textSecondary }
                Label { anchors.right: parent.right; text: Fmt.duration(np.app.duration / 1000); size: 12; weight: 600; color: Theme.textSecondary }
            }

            Item {
                width: parent.width
                height: Theme.u(76)
                IconButton {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    path: MI.shuffle
                    iconSize: 22
                    color: np.app.shuffled ? Theme.accent : Theme.textSecondary
                    label: qsTr("Shuffle")
                    onClicked: np.app.shuffle()
                }
                Row {
                    anchors.centerIn: parent
                    spacing: Theme.u(22)
                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        path: MI.previous
                        filled: true
                        iconSize: 30
                        label: qsTr("Previous")
                        onClicked: np.app.previous()
                    }
                    Rectangle {
                        width: Theme.u(72)
                        height: width
                        radius: width / 2
                        color: "white"
                        Accessible.role: Accessible.Button
                        Accessible.name: np.app.playing ? qsTr("Pause") : qsTr("Play")
                        Spinner { anchors.centerIn: parent; running: np.app.loading }
                        Icon {
                            anchors.centerIn: parent
                            visible: !np.app.loading
                            path: np.app.playing ? MI.pause : MI.play
                            filled: true
                            size: 32
                            color: Theme.accentInk
                        }
                        Pressable { anchors.fill: parent; radius: width / 2; onClicked: np.app.toggle() }
                    }
                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        path: MI.next
                        filled: true
                        iconSize: 30
                        label: qsTr("Next")
                        onClicked: np.app.next(false)
                    }
                }
                IconButton {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    path: MI.repeat
                    iconSize: 22
                    color: np.app.repeat !== "off" ? Theme.accent : Theme.textSecondary
                    label: np.app.repeat === "off" ? qsTr("Repeat is off") : np.app.repeat === "all" ? qsTr("Repeat all") : qsTr("Repeat this song")
                    onClicked: np.app.repeat = np.app.repeat === "off" ? "all" : np.app.repeat === "all" ? "one" : "off"
                    Label {
                        visible: np.app.repeat === "one"
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Theme.u(6)
                        text: "1"
                        size: 11
                        weight: 700
                        color: Theme.accent
                    }
                }
            }

            SegmentedControl {
                width: parent.width
                segmentHeight: Theme.u(40)
                options: [["", qsTr("Cover")], ["lyrics", qsTr("Lyrics")], ["queue", qsTr("Up next")]]
                current: np.panel
                onPicked: (v) => np.panel = v
            }
        }
    }
}
