import QtQuick
import QtQuick.Shapes

// Pull to refresh, Android's way, in Wild OS's look. Pulling down at the top
// of the list brings a round spinner down with the finger, its arc growing
// as the pull nears the point of no return; letting go past it emits
// refresh() and the spinner turns until refreshing goes false, then shrinks
// away. Letting go before it sends it back up. The content itself only
// stretches (Stretch), as on Android 12 and later.
//
//   ListView { id: list }
//   Stretch { target: list }
//   RefreshControl {
//       target: list
//       refreshing: Updates.state === "checking"
//       onRefresh: Updates.check()
//   }
//
// Put it as a sibling over the list (it fills its parent and draws nothing
// until pulled). Page has one built in: set refreshable on the page.
Item {
    id: control
    property Flickable target
    property bool refreshing: false
    property bool active: true
    // Where the spinner rests while refreshing, below this offset from the
    // top of the parent (a page puts it under its status bar).
    property real topOffset: 0
    signal refresh()

    readonly property real size: Theme.u(40)
    // How far the content has to be pulled (its overshoot, which already
    // resists the finger) before letting go refreshes.
    readonly property real threshold: Theme.u(56)
    readonly property real pull: target && target.verticalOvershoot < 0 ? -target.verticalOvershoot : 0
    readonly property real progress: Math.min(1, pull / threshold)
    property bool armed: false
    property bool settling: false

    anchors.fill: parent
    z: 10

    Connections {
        target: control.target
        function onDraggingVerticallyChanged() {
            if (!control.target.draggingVertically && control.armed && control.active && !control.refreshing) {
                Trace.log("refresh started")
                control.refresh()
            }
            control.armed = false
        }
    }
    onProgressChanged: if (target && target.draggingVertically && progress >= 1) armed = true

    readonly property real restY: topOffset + Theme.u(16)
    readonly property bool showing: refreshing || pull > 0 || hide.running

    Item {
        id: disc
        width: control.size
        height: control.size
        x: (control.width - width) / 2
        visible: control.active && control.showing
        y: control.refreshing ? control.restY
                              : control.topOffset - control.size + Math.min(control.pull, control.threshold) * 1.3
        Behavior on y {
            enabled: (!(control.target && control.target.draggingVertically)) && !Theme.reducedMotion
            SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 }
        }

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: Theme.surface2
        }

        Shape {
            id: arc
            anchors.centerIn: parent
            width: Theme.u(22)
            height: width
            preferredRendererType: Shape.CurveRenderer
            property real sweep: control.refreshing ? spin.sweep : 20 + 250 * control.progress
            rotation: control.refreshing ? spin.angle : control.progress * 200
            opacity: control.refreshing || control.armed ? 1 : 0.5 + 0.5 * control.progress
            ShapePath {
                strokeColor: Theme.accentStrong
                strokeWidth: Theme.u(2.6)
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: arc.width / 2
                    centerY: arc.height / 2
                    radiusX: arc.width / 2 - Theme.u(2)
                    radiusY: radiusX
                    startAngle: -90
                    sweepAngle: arc.sweep
                }
            }
        }

        // The arc chases itself while refreshing: it turns steadily and
        // grows and shrinks, as Android's spinner does.
        QtObject {
            id: spin
            property real angle: 0
            property real sweep: 40
        }
        NumberAnimation {
            target: spin; property: "angle"; from: 0; to: 360
            duration: 1100; loops: Animation.Infinite
            running: control.refreshing && !Theme.reducedMotion
        }
        SequentialAnimation {
            running: control.refreshing && !Theme.reducedMotion
            loops: Animation.Infinite
            NumberAnimation { target: spin; property: "sweep"; from: 40; to: 270; duration: 650; easing.type: Easing.InOutCubic }
            NumberAnimation { target: spin; property: "sweep"; from: 270; to: 40; duration: 650; easing.type: Easing.InOutCubic }
        }

        scale: 1
        NumberAnimation {
            id: hide
            target: disc; property: "scale"; from: 1; to: 0
            duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve
            onFinished: disc.scale = 1
        }
    }

    onRefreshingChanged: {
        if (!refreshing) {
            hide.restart()
            Trace.log("refresh finished")
        }
    }
}
