import QtQuick
import QtQuick.Effects
import "AppIconArt.js" as Art

// A Wild OS app icon (the Wild set) at any size, look and shape.
//
//   AppIcon { key: "messages"; size: Theme.u(60) }
//   AppIcon { key: "camera"; look: "tinted"; tint: Theme.accent; shape: "circle" }
//   AppIcon { key: "clock"; live: true }
//
// key: phone, messages, camera, photos, browser, mail, music, maps, clock,
// calendar, weather, calculator, notes, files, contacts, store, settings
// (see AppIconArt.has). look: colour (default), dark, tinted, clear.
// shape: rounded (default), circle, squircle, natural.
//
// The calendar shows today. With live set (home, the app grid), the icons
// the build brief names move: the clock keeps the time with a sweeping
// second hand, the map's location dot pulses, the music bars move while
// playing is set, and the weather shows temperature when there is one.
// badge puts the unread count on the corner. Reduced motion stops every
// animation; the clock still tells the time.
//
// For an app without Wild OS art, set `source` to its own icon instead of
// `key`: it is drawn at 62 percent on an empty tile of the same look and
// shape, so it sits in the set. A Wild OS platform app's icon.svg is a
// whole tile already (its own rounded square from 4 to 60 of 64): set
// `tiled` too and it fills the shape instead, cut to it, at the size of
// the set's own icons.
Item {
    id: icon
    property string key
    property string look: "colour"
    property string shape: "rounded"
    property color tint: Theme.accent
    property real size: 60
    property var date: null
    property url source
    property bool tiled: false
    property bool live: false
    property bool playing: false
    property string temperature: ""
    property int badge: 0
    // The set's one soft drop shadow (0 3px 8px at 22%).
    property bool shadow: true

    readonly property bool known: Art.has(key)
    // Art that clips itself to the tile (the map's roads run off its edge):
    // Qt's SVG renderer ignores clipPath, so the shape cuts it here instead.
    readonly property bool clipped: known && Art.clips(key)
    readonly property real k: size / 64
    readonly property bool still: Theme.reducedMotion
    // Parts drawn over the art in the look's glyph colour.
    readonly property bool liveArt: live && known && (key === "clock" || key === "music"
                                                      || key === "maps" || key === "weather")

    implicitWidth: size
    implicitHeight: size

    property date now: new Date()
    readonly property bool timed: key === "clock" || key === "calendar"
    Timer {
        // The calendar turns at midnight; the clock's hands move each
        // minute, on the minute.
        running: icon.timed && icon.date === null && icon.visible
        interval: (60 - new Date().getSeconds()) * 1000
        repeat: true
        onTriggered: {
            interval = 60 * 1000
            icon.now = new Date()
        }
    }

    Item {
        id: art
        anchors.fill: parent
        visible: !icon.shadow
        layer.enabled: icon.shadow

        Image {
            anchors.fill: parent
            visible: !icon.known && !icon.tiled && icon.source.toString() !== ""
            source: visible ? Art.tileUrl(icon.look, icon.shape, icon.tint) : ""
            sourceSize: Qt.size(icon.size * 2, icon.size * 2)
            smooth: true
        }
        Image {
            anchors.centerIn: parent
            width: parent.width * 0.62
            height: width
            visible: !icon.known && !icon.tiled
            source: visible ? icon.source : ""
            sourceSize: Qt.size(width * 2, height * 2)
            smooth: true
            mipmap: true
        }
        // The whole tile, cut to the chosen shape so a store app sits among
        // circles as one.
        Image {
            id: own
            anchors.fill: parent
            visible: false
            source: icon.tiled && !icon.known ? icon.source : ""
            sourceSize: Qt.size(icon.size * 2, icon.size * 2)
            smooth: true
            mipmap: true
        }
        Image {
            id: shapeMask
            anchors.fill: parent
            visible: false
            source: own.source.toString() !== "" || icon.clipped ? Art.maskUrl(icon.shape, icon.key) : ""
            sourceSize: Qt.size(icon.size * 2, icon.size * 2)
            smooth: true
        }
        MultiEffect {
            anchors.fill: parent
            visible: own.source.toString() !== ""
            source: own
            maskEnabled: true
            maskSource: shapeMask
            // Soft edges from the mask's own antialiasing.
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }
        Image {
            id: knownArt
            anchors.fill: parent
            visible: icon.known && !icon.clipped
            source: icon.known
                ? Art.url(icon.key, icon.look, icon.shape, icon.tint,
                          icon.timed ? (icon.date || icon.now) : undefined, icon.liveArt)
                : ""
            sourceSize: Qt.size(icon.size * 2, icon.size * 2)
            smooth: true
            mipmap: true
        }
        MultiEffect {
            anchors.fill: parent
            visible: icon.clipped
            source: knownArt
            maskEnabled: true
            maskSource: shapeMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        // The clock: hour and minute hands in ink, the second hand in clay
        // sweeping once a minute.
        Item {
            id: clock
            anchors.fill: parent
            visible: icon.liveArt && icon.key === "clock"
            readonly property color ink: "#2a2622"
            readonly property date t: icon.date || icon.now
            component Hand: Rectangle {
                id: hand
                property real length
                property real angle
                x: 32 * icon.k - width / 2
                y: (32 - length) * icon.k
                height: length * icon.k
                radius: width / 2
                antialiasing: true
                transform: Rotation { origin.x: hand.width / 2; origin.y: hand.height; angle: hand.angle }
            }
            Hand { length: 9.5; width: 2.6 * icon.k; color: clock.ink; angle: (clock.t.getHours() % 12) * 30 + clock.t.getMinutes() * 0.5 }
            Hand { length: 13.5; width: 2 * icon.k; color: clock.ink; angle: clock.t.getMinutes() * 6 }
            // The second hand turns about the dial's centre: its holder is
            // centred there and the hand runs from 3 past it to 15 short of
            // the rim, as on the board.
            Item {
                x: (32 - 15) * icon.k
                y: (32 - 15) * icon.k
                width: 30 * icon.k
                height: 30 * icon.k
                visible: !Theme.reducedMotion
                Rectangle {
                    x: (parent.width - width) / 2
                    width: Math.max(1, 1.2 * icon.k)
                    height: 18 * icon.k
                    color: "#c8634d"
                    antialiasing: true
                }
                RotationAnimator on rotation {
                    running: clock.visible && !Theme.reducedMotion
                    from: new Date().getSeconds() * 6
                    to: from + 360
                    duration: 60000
                    loops: Animation.Infinite
                }
            }
            Rectangle {
                x: (32 - 1.8) * icon.k
                y: x
                width: 3.6 * icon.k
                height: width
                radius: width / 2
                color: "#c8634d"
            }
        }

        // Music: four bars, moving while something plays.
        Row {
            visible: icon.liveArt && icon.key === "music"
            x: 20.5 * icon.k
            y: 19 * icon.k
            height: 26 * icon.k
            spacing: 3 * icon.k
            Repeater {
                model: [[0.9, 0, 14], [1.07, 0.11, 24], [1.24, 0.22, 18], [1.41, 0.33, 21]]
                Rectangle {
                    required property var modelData
                    width: 3.6 * icon.k
                    height: 26 * icon.k
                    radius: width / 2
                    color: "#fbf7f0"
                    antialiasing: true
                    property real level: modelData[2] / 26
                    transform: Scale { origin.y: 26 * icon.k; yScale: level }
                    // Only while the bars are drawn: a running animation
                    // ticks the app's main thread every frame, shown or not,
                    // and the shell keeps several music icons made.
                    SequentialAnimation on level {
                        running: icon.liveArt && icon.playing && !icon.still
                        loops: Animation.Infinite
                        PauseAnimation { duration: modelData[1] * 1000 }
                        NumberAnimation { to: 1; duration: modelData[0] * 500; easing.type: Easing.InOutSine }
                        NumberAnimation { to: 0.35; duration: modelData[0] * 500; easing.type: Easing.InOutSine }
                        onStopped: level = modelData[2] / 26
                    }
                }
            }
        }

        // Maps: the location dot, its ring pulsing out.
        Item {
            id: mapsDot
            anchors.fill: parent
            visible: icon.liveArt && icon.key === "maps"
            Rectangle {
                id: ring
                property real r: 4
                x: (32 - r) * icon.k
                y: x
                width: 2 * r * icon.k
                height: width
                radius: width / 2
                color: "transparent"
                border.width: 2 * icon.k
                border.color: "#fbf7f0"
                opacity: 0
                ParallelAnimation {
                    // Named, not parent: inside an animation parent is the icon's
                    // own parent, always shown, so the pulse ran with the
                    // screen off and kept the render loop ticking.
                    running: mapsDot.visible && !icon.still
                    loops: Animation.Infinite
                    NumberAnimation { target: ring; property: "r"; from: 4; to: 13; duration: 2200; easing.type: Easing.OutQuad }
                    NumberAnimation { target: ring; property: "opacity"; from: 0.8; to: 0; duration: 2200; easing.type: Easing.OutQuad }
                }
            }
            Rectangle {
                x: (32 - 6.1) * icon.k
                y: x
                width: 12.2 * icon.k
                height: width
                radius: width / 2
                color: "#c8634d"
                border.width: 2.2 * icon.k
                border.color: "#fbf7f0"
            }
        }

        // Weather: the temperature under the cloud, when there is one.
        Text {
            visible: icon.liveArt && icon.key === "weather" && icon.temperature !== ""
            x: 33 * icon.k - width / 2
            y: 52 * icon.k - font.pixelSize * 0.8
            text: icon.temperature
            color: "#fbf7f0"
            font.family: Theme.fontUi
            font.pixelSize: 15 * icon.k
            font.weight: Theme.weight(Font.DemiBold)
            font.letterSpacing: -0.3 * icon.k
        }
    }

    MultiEffect {
        visible: icon.shadow
        source: art
        anchors.fill: art
        autoPaddingEnabled: true
        shadowEnabled: true
        shadowColor: "#000000"
        shadowOpacity: 0.22
        shadowBlur: 1
        blurMax: Math.max(1, Math.round(8 * icon.size / 60))
        shadowVerticalOffset: 3 * icon.size / 60
    }

    // Unread, on the corner (Messages and Mail).
    Rectangle {
        visible: icon.badge > 0
        x: icon.width + 6 * icon.size / 60 - width
        y: -6 * icon.size / 60
        height: 22 * icon.size / 60
        width: Math.max(height, count.implicitWidth + 12 * icon.size / 60)
        radius: height / 2
        color: "#e5484d"
        Text {
            id: count
            anchors.centerIn: parent
            text: icon.badge > 99 ? "99+" : String(icon.badge)
            color: "#ffffff"
            font.family: Theme.fontUi
            font.pixelSize: 12 * icon.size / 60
            font.weight: Theme.weight(Font.Bold)
        }
    }
}
