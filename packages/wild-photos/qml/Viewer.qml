import QtQuick
import QtMultimedia
import Wild.Ui
import WildPhotos.Backend

// One photo on black. Opens from the thumbnail that was tapped (scale 0.6
// to 1 over 480 ms, fade over 300 ms, as Proto.dc.html) and closes back to
// it. Swipe sideways for the next photo, pinch or double tap to zoom, tap
// to hide the buttons. A video plays in place of the photo: tap to play or
// pause, with a scrubber over the buttons.
Item {
    id: viewer
    property var app
    property var photos: []
    property int index: 0
    property rect origin: Qt.rect(width / 2, height / 2, 0, 0)
    property bool open: false
    property bool chrome: true
    readonly property string current: photos.length > 0 && index >= 0 && index < photos.length ? photos[index] : ""
    readonly property var player: pager.currentItem && pager.currentItem.video ? pager.currentItem.player : null

    function clock(ms) {
        const s = Math.floor(Math.max(0, ms) / 1000)
        const h = Math.floor(s / 3600)
        const m = Math.floor(s / 60) % 60
        const ss = ("0" + (s % 60)).slice(-2)
        return h > 0 ? h + ":" + ("0" + m).slice(-2) + ":" + ss : m + ":" + ss
    }

    visible: open || stage.opacity > 0
    enabled: open

    PhotoGrid {
        id: everything
        library: Library
    }

    function show(list, i, rect) {
        photos = list
        index = i
        origin = rect
        chrome = true
        pager.positionViewAtIndex(i, ListView.Beginning)
        pager.currentIndex = i
        open = true
    }

    function showPath(path) {
        const i = everything.photos.indexOf(path)
        show(i >= 0 ? everything.photos : [path], Math.max(0, i), Qt.rect(width / 2, height / 2, 0, 0))
    }

    function close() {
        open = false
    }

    function removed(paths) {
        if (!open) return
        const left = photos.filter(p => paths.indexOf(p) < 0)
        if (left.length === 0) {
            close()
            return
        }
        const i = Math.min(index, left.length - 1)
        photos = left
        index = i
        pager.positionViewAtIndex(i, ListView.Beginning)
    }

    Keys.onEscapePressed: close()
    Keys.onBackPressed: close()

    Item {
        id: stage
        anchors.fill: parent
        opacity: viewer.open ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.ms(300); easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }

        transform: Scale {
            id: grow
            origin.x: viewer.origin.x + viewer.origin.width / 2
            origin.y: viewer.origin.y + viewer.origin.height / 2
            xScale: viewer.open ? 1 : 0.6
            yScale: xScale
            Behavior on xScale { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtBounce.spring; damping: Theme.qtBounce.damping; epsilon: 0.001 } }
        }

        Rectangle {
            anchors.fill: parent
            color: "#000000"
        }

        ListView {
            id: pager
            anchors.fill: parent
            orientation: ListView.Horizontal
            snapMode: ListView.SnapOneItem
            highlightRangeMode: ListView.StrictlyEnforceRange
            highlightMoveDuration: Theme.ms(300)
            boundsBehavior: Flickable.StopAtBounds
            model: viewer.photos
            cacheBuffer: width
            interactive: currentItem ? !currentItem.zoomed : true
            onCurrentIndexChanged: if (viewer.open) viewer.index = currentIndex

            delegate: Flickable {
                id: page
                required property string modelData
                required property int index
                readonly property bool zoomed: zoom > 1.01
                property real zoom: 1
                readonly property bool video: Library.isVideo(modelData)
                readonly property bool current: ListView.isCurrentItem && viewer.open
                readonly property var player: movie.item ? movie.item.player : null
                property bool seen: false
                onCurrentChanged: if (current) seen = true
                Component.onCompleted: if (current) seen = true

                width: pager.width
                height: pager.height
                clip: true
                contentWidth: width * zoom
                contentHeight: height * zoom
                boundsBehavior: Flickable.StopAtBounds
                interactive: zoomed

                function setZoom(z, cx, cy) {
                    const nz = Math.max(1, Math.min(4, z))
                    const fx = (contentX + cx) / contentWidth
                    const fy = (contentY + cy) / contentHeight
                    zoom = nz
                    contentX = Math.max(0, Math.min(contentWidth - width, fx * contentWidth - cx))
                    contentY = Math.max(0, Math.min(contentHeight - height, fy * contentHeight - cy))
                }

                Image {
                    visible: !page.video
                    width: page.contentWidth
                    height: page.contentHeight
                    source: page.video ? "" : "file://" + page.modelData.split("/").map(encodeURIComponent).join("/")
                    sourceSize: Qt.size(pager.width * 2, pager.height * 2)
                    fillMode: Image.PreserveAspectFit
                    autoTransform: true
                    asynchronous: true
                    smooth: true
                    mipmap: true
                }

                // Loaded once the page has been shown and kept while it is
                // near, so swiping back carries on where it paused.
                Loader {
                    id: movie
                    width: page.width
                    height: page.height
                    active: page.video && page.seen
                    sourceComponent: Item {
                        readonly property alias player: player

                        Connections {
                            target: page
                            function onCurrentChanged() { if (!page.current) player.pause() }
                        }

                        // The grid's thumbnail until the first frame is up.
                        Image {
                            anchors.fill: parent
                            visible: player.playbackState !== MediaPlayer.PlayingState && player.position === 0
                            source: "image://thumb/" + encodeURIComponent(page.modelData)
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                        }
                        MediaPlayer {
                            id: player
                            source: "file://" + page.modelData.split("/").map(encodeURIComponent).join("/")
                            videoOutput: output
                            audioOutput: AudioOutput {}
                            onMediaStatusChanged: if (mediaStatus === MediaPlayer.EndOfMedia) viewer.chrome = true
                        }
                        VideoOutput {
                            id: output
                            anchors.fill: parent
                            fillMode: VideoOutput.PreserveAspectFit
                        }

                        Rectangle {
                            anchors.centerIn: parent
                            visible: player.playbackState !== MediaPlayer.PlayingState
                            width: Theme.u(64)
                            height: width
                            radius: width / 2
                            color: Qt.rgba(0, 0, 0, 0.4)
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Play")
                            Icon {
                                anchors.centerIn: parent
                                anchors.horizontalCenterOffset: Theme.u(2)
                                path: "M8 5.5v13l10.5-6.5z"
                                size: 28
                                filled: true
                                color: "#ffffff"
                            }
                        }
                    }
                }

                // A video has no zoom: a tap plays or pauses it at once, and
                // the buttons go while it plays.
                MouseArea {
                    anchors.fill: parent
                    visible: page.video
                    onClicked: {
                        if (!page.player) return
                        if (page.player.playbackState === MediaPlayer.PlayingState) {
                            page.player.pause()
                            viewer.chrome = true
                        } else {
                            page.player.play()
                            viewer.chrome = false
                        }
                    }
                }

                PinchArea {
                    visible: !page.video
                    width: page.contentWidth
                    height: page.contentHeight
                    property real startZoom: 1
                    onPinchStarted: startZoom = page.zoom
                    onPinchUpdated: (p) => page.setZoom(startZoom * p.scale, p.center.x - page.contentX, p.center.y - page.contentY)

                    MouseArea {
                        anchors.fill: parent
                        onClicked: tapTimer.restart()
                        onDoubleClicked: (m) => {
                            tapTimer.stop()
                            page.setZoom(page.zoomed ? 1 : 2.5, m.x - page.contentX, m.y - page.contentY)
                        }
                        Timer {
                            id: tapTimer
                            interval: 250
                            onTriggered: viewer.chrome = !viewer.chrome
                        }
                    }
                }
            }
        }

        // Back, the date, then Share and Delete at the bottom.
        Item {
            anchors.fill: parent
            opacity: viewer.chrome ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }

            RoundButton {
                id: back
                x: Theme.u(16)
                y: Theme.topInset + Theme.u(18)
                icon: "back"
                Accessible.name: qsTr("Close photo")
                onClicked: viewer.close()
            }
            Column {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: back.verticalCenter
                width: parent.width - 2 * Theme.u(72)
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: viewer.current ? Library.dateText(viewer.current) : ""
                    size: 15
                    weight: 600
                    elide: Text.ElideRight
                }
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    visible: viewer.current && Library.hasLocation(viewer.current)
                    text: Sharer.stripMetadata ? qsTr("Location saved. Removed when shared") : qsTr("Location saved in this photo")
                    size: 12
                    color: Theme.textSecondary
                    elide: Text.ElideRight
                }
            }

            // For a video: elapsed, the scrubber, then the length.
            Item {
                visible: viewer.player !== null && viewer.player.duration > 0
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: actions.top
                anchors.leftMargin: Theme.u(24)
                anchors.rightMargin: Theme.u(24)
                anchors.bottomMargin: Theme.u(16)
                height: Theme.u(32)

                Label {
                    id: elapsed
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.u(44)
                    text: viewer.player ? viewer.clock(scrub.pressed ? scrub.value : viewer.player.position) : ""
                    size: 12
                    weight: 600
                }
                Label {
                    id: total
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.u(44)
                    horizontalAlignment: Text.AlignRight
                    text: viewer.player ? viewer.clock(viewer.player.duration) : ""
                    size: 12
                    weight: 600
                    color: Theme.textSecondary
                }
                Item {
                    id: scrub
                    anchors.left: elapsed.right
                    anchors.right: total.left
                    anchors.leftMargin: Theme.u(8)
                    anchors.rightMargin: Theme.u(8)
                    height: parent.height
                    readonly property bool pressed: seek.pressed
                    property real value: 0
                    readonly property real fraction: !viewer.player || viewer.player.duration <= 0 ? 0
                        : Math.max(0, Math.min(1, (pressed ? value : viewer.player.position) / viewer.player.duration))
                    Accessible.role: Accessible.Slider
                    Accessible.name: qsTr("Position")

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width
                        height: Theme.u(3)
                        radius: height / 2
                        color: Qt.rgba(1, 1, 1, 0.25)
                        Rectangle {
                            width: parent.width * scrub.fraction
                            height: parent.height
                            radius: parent.radius
                            color: "#ffffff"
                        }
                    }
                    Rectangle {
                        x: parent.width * scrub.fraction - width / 2
                        anchors.verticalCenter: parent.verticalCenter
                        width: Theme.u(scrub.pressed ? 14 : 10)
                        height: width
                        radius: width / 2
                        color: "#ffffff"
                    }

                    // Taller than the line, so a thumb finds it.
                    MouseArea {
                        id: seek
                        anchors.fill: parent
                        anchors.topMargin: -Theme.u(8)
                        anchors.bottomMargin: -Theme.u(8)
                        preventStealing: true
                        function at(x) {
                            return Math.max(0, Math.min(1, x / scrub.width)) * viewer.player.duration
                        }
                        onPressed: (m) => { scrub.value = at(m.x) }
                        onPositionChanged: (m) => { if (pressed) scrub.value = at(m.x) }
                        onReleased: viewer.player.position = scrub.value
                    }
                }
            }

            Row {
                id: actions
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Theme.u(24) + Theme.bottomInset
                spacing: Theme.u(24)
                RoundButton {
                    icon: "share"
                    Icon {
                        anchors.centerIn: parent
                        path: "M12 15V3M7 8l5-5 5 5M5 12v7a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2v-7"
                        size: 22
                        }
                    iconSize: 0
                    Accessible.name: qsTr("Share")
                    onClicked: viewer.app.share([viewer.current])
                }
                RoundButton {
                    icon: "trash"
                    iconSize: 22
                    Accessible.name: qsTr("Delete")
                    onClicked: viewer.app.askDelete([viewer.current])
                }
            }
        }
    }
}
