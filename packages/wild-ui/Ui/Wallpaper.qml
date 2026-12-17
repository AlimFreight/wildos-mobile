import QtQuick
import QtQuick.Effects

// A wallpaper picture by style.conf id (or a photo's path), cropped to fill,
// under the design's dimming gradient. With a radius the picture is clipped
// to the rounded shape (thumbnails, previews); that needs the GPU scene
// graph, so under Qt's software renderer rounded wallpapers show only their
// ground colour.
Rectangle {
    id: wall
    property string wallpaper: "ember"
    property real dimTop: 0.14
    property real dimBottom: 0.20
    property alias status: img.status

    color: Wallpapers.grounds[wallpaper] !== undefined ? Wallpapers.grounds[wallpaper] : Theme.bgWallUnder
    clip: radius === 0

    Image {
        id: img
        anchors.fill: parent
        visible: wall.radius === 0
        source: Wallpapers.source(wall.wallpaper)
        fillMode: Image.PreserveAspectCrop
        sourceSize.width: Math.max(1, wall.width * 1.5)
        asynchronous: true
        cache: true
    }
    Item {
        id: mask
        anchors.fill: parent
        visible: false
        layer.enabled: wall.radius > 0
        Rectangle {
            anchors.fill: parent
            radius: wall.radius
        }
    }
    MultiEffect {
        anchors.fill: parent
        visible: wall.radius > 0 && img.status === Image.Ready
        source: img
        maskEnabled: true
        maskSource: mask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
    }
    Rectangle {
        anchors.fill: parent
        radius: wall.radius
        visible: wall.dimTop > 0 || wall.dimBottom > 0
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(14 / 255, 16 / 255, 20 / 255, wall.dimTop) }
            GradientStop { position: 1; color: Qt.rgba(14 / 255, 16 / 255, 20 / 255, wall.dimBottom) }
        }
    }
}
