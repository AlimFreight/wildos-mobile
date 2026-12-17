import QtQuick
import WildShell
import WildShell.Backend

// The shared background: the chosen wallpaper (style.conf) under a vertical dimming
// gradient. Lock uses 0.21 to 0.30, Home 0.24 to 0.35.
Rectangle {
    id: wall
    property real dimTop: 0.24
    property real dimBottom: 0.35
    property real brightness: 1

    color: Theme.bgWallUnder

    Image {
        anchors.fill: parent
        source: Style.wallpaperSource
        fillMode: Image.PreserveAspectCrop
        sourceSize.height: parent.height
        asynchronous: true
        cache: true
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(14 / 255, 16 / 255, 20 / 255, wall.dimTop) }
            GradientStop { position: 1; color: Qt.rgba(14 / 255, 16 / 255, 20 / 255, wall.dimBottom) }
        }
    }

    // Recents and the shade show the wallpaper at 30 to 35 percent brightness.
    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: 1 - wall.brightness
    }
}
