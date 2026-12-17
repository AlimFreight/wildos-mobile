import QtQuick
import WildShell

// T1: a control gives under the finger the moment it is touched and springs
// back on release, not on a timer after it. Bind scale to value; amount is
// 0 at rest and 1 fully pressed, for anything else that goes with the press
// (a tighter corner, a darker fill).
//
//     PressScale { id: press; pressed: tap.pressed }
//     scale: press.value
Spring {
    id: press
    property bool pressed: false
    // Buttons and tiles 0.94 (the build brief's press scale); app icons
    // (G4) 0.92.
    property real depth: Theme.pressScale
    readonly property real amount: depth < 1 ? (1 - value) / (1 - depth) : 0
    token: Motion.spatialFast
    precision: 0.001
    // Reduce motion: no press scaling (the brief).
    to: pressed && !Motion.reduced ? depth : 1
}
