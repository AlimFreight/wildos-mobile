import QtQuick
import WildShell

// The 140 x 5 bar at the bottom of every screen: white, or ink over a
// light surface.
Rectangle {
    property bool pressed: false
    width: Theme.u(140)
    height: Theme.u(5)
    radius: Theme.u(3)
    color: Theme.textPrimary
    transform: Scale {
        origin.x: Theme.u(70)
        xScale: pressed ? 1.25 : 1
        Behavior on xScale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
    }
}
