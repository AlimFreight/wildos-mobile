import QtQuick
import QtMultimedia
import Wild.Ui
import WildChat.Backend

// A photo or video full screen, over black. Pinch and double tap zoom
// photos; videos play with a tap to pause. Back or the close button leaves.
Item {
    id: viewer
    property url source
    property bool isVideo: false
    property string thumb
    property bool open: false
    property int fileId: 0

    Connections {
        target: Telegram
        function onFileChanged(id) {
            if (viewer.open && id === viewer.fileId && viewer.source.toString().length === 0) viewer.source = Telegram.fileUrl(id, false)
        }
    }

    function show(url, video, preview, file) {
        fileId = file || 0
        source = url
        isVideo = video
        thumb = preview || ""
        open = true
        if (video && url.toString().length > 0) player.play()
    }
    function close() {
        player.stop()
        open = false
    }
    onSourceChanged: if (open && isVideo && source.toString().length > 0) player.play()

    visible: open || opacity > 0
    opacity: open ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
    onOpenChanged: open ? BackHandlers.add(viewer, () => { viewer.close(); return true }) : BackHandlers.remove(viewer)

    Rectangle { anchors.fill: parent; color: "black" }
    MouseArea { anchors.fill: parent }

    Flickable {
        id: flick
        visible: !viewer.isVideo
        anchors.fill: parent
        contentWidth: Math.max(width, photo.width * photo.scale)
        contentHeight: Math.max(height, photo.height * photo.scale)
        clip: true
        Image {
            id: photo
            width: flick.width
            height: flick.height
            fillMode: Image.PreserveAspectFit
            source: viewer.isVideo ? "" : (viewer.source.toString().length > 0 ? viewer.source : viewer.thumb)
            transformOrigin: Item.TopLeft
            asynchronous: true
        }
        PinchArea {
            anchors.fill: parent
            pinch.target: photo
            pinch.minimumScale: 1
            pinch.maximumScale: 4
            MouseArea {
                anchors.fill: parent
                onDoubleClicked: photo.scale = photo.scale > 1 ? 1 : 2
                onClicked: chrome.visible = !chrome.visible
            }
        }
    }

    MediaPlayer {
        id: player
        source: viewer.isVideo ? viewer.source : ""
        videoOutput: video
        audioOutput: AudioOutput {}
    }
    VideoOutput {
        id: video
        visible: viewer.isVideo
        anchors.fill: parent
        MouseArea {
            anchors.fill: parent
            onClicked: player.playbackState === MediaPlayer.PlayingState ? player.pause() : player.play()
        }
    }
    Image {
        visible: viewer.isVideo && player.playbackState !== MediaPlayer.PlayingState && player.position === 0
        anchors.fill: parent
        fillMode: Image.PreserveAspectFit
        source: viewer.isVideo ? viewer.thumb : ""
    }
    Label {
        visible: viewer.isVideo && viewer.source.toString().length === 0
        anchors.centerIn: parent
        text: qsTr("Downloading")
        size: 15
        color: Theme.textSecondary
    }

    Item {
        id: chrome
        anchors.fill: parent
        RoundButton {
            x: Theme.u(16)
            y: Theme.topInset + Theme.u(12)
            icon: "close"
            Accessible.name: qsTr("Close")
            onClicked: viewer.close()
        }
        Rectangle {
            visible: viewer.isVideo && player.duration > 0
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Theme.u(24)
            anchors.bottomMargin: Theme.bottomInset + Theme.u(32)
            height: Theme.u(4)
            radius: height / 2
            color: Qt.rgba(1, 1, 1, 0.25)
            Rectangle {
                width: parent.width * (player.duration > 0 ? player.position / player.duration : 0)
                height: parent.height
                radius: parent.radius
                color: "white"
            }
        }
    }
}
