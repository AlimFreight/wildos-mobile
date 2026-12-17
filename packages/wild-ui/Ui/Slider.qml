import QtQuick

// A horizontal slider for levels (volume, brightness, text size), as on the
// Settings board: a 40 point #2a2e36 track with 10 corners, filled with the
// accent from the left up to a square leading edge; no knob. moved() fires
// while dragging; released() once at the end.
Item {
    id: slider
    property real from: 0
    property real to: 1
    property real value: 0
    property real stepSize: 0
    readonly property bool pressed: area.pressed
    signal moved(real value)
    signal released(real value)

    readonly property real position: to > from ? Math.max(0, Math.min(1, (value - from) / (to - from))) : 0
    readonly property real corner: Theme.u(10)

    implicitHeight: Theme.u(40)
    height: implicitHeight
    opacity: enabled ? 1 : 0.4
    Accessible.role: Accessible.Slider

    Rectangle {
        anchors.fill: parent
        radius: slider.corner
        color: Theme.sliderTrack
    }
    Rectangle {
        height: parent.height
        width: parent.width * slider.position
        color: Theme.accent
        topLeftRadius: slider.corner
        bottomLeftRadius: slider.corner
        // Square at the leading edge, until it meets the track's own corner.
        readonly property real endRadius: Math.max(0, slider.corner - (slider.width - width))
        topRightRadius: endRadius
        bottomRightRadius: endRadius
    }

    function valueAt(px) {
        let p = Math.max(0, Math.min(1, px / slider.width))
        let v = from + p * (to - from)
        if (stepSize > 0) {
            v = from + Math.round((v - from) / stepSize) * stepSize
        }
        return v
    }

    MouseArea {
        id: area
        anchors.fill: parent
        preventStealing: true
        cursorShape: Qt.PointingHandCursor
        onPressed: (m) => { slider.value = slider.valueAt(m.x); slider.moved(slider.value) }
        onPositionChanged: (m) => { if (pressed) { slider.value = slider.valueAt(m.x); slider.moved(slider.value) } }
        onReleased: slider.released(slider.value)
    }
}
