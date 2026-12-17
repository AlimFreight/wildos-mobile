import QtQuick

// A tappable area with the shared press feedback: a soft white wash that
// fades in quickly and out on the same curve. Put content inside.
//
// Buttons and tiles also set scaleTarget (usually their root) to shrink it
// to Theme.pressScale while held, on the bounce spring; rows leave it
// unset and keep only the wash. Reduced motion turns the shrink off.
MouseArea {
    id: area
    property real radius: 0
    property real washOpacity: 0.06
    property bool feedback: true
    property Item scaleTarget: null

    hoverEnabled: false
    cursorShape: Qt.PointingHandCursor

    // The press is a spring (the brief: anything that moves), so a quick
    // tap gives and comes back with a little bounce, and a new press picks
    // up from wherever the last one left it.
    Spring {
        id: squeeze
        token: Theme.springBounce
        precision: 0.001
        to: area.pressed && area.enabled && area.feedback && !Theme.reducedMotion ? Theme.pressScale : 1
    }
    Binding {
        target: area.scaleTarget
        property: "scale"
        value: squeeze.value
        when: area.scaleTarget !== null
    }

    Rectangle {
        anchors.fill: parent
        radius: area.radius
        color: Theme.pressWash
        opacity: area.feedback && area.pressed && area.enabled ? area.washOpacity : 0
        Behavior on opacity { NumberAnimation { duration: Theme.pressMs } }
    }
}
