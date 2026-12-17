pragma Singleton
import QtQuick
import WildShell.Backend

// The motion tokens (polish doc, M1 and A7). Everything that moves goes
// through these, so the feel is tuned here and nowhere else.
//
// Spatial tokens drive Spring (position, scale, size, corner radius) and may
// overshoot. Effect tokens are for colour and opacity: critically damped,
// they never overshoot, and as Qt's colour and opacity animations take a
// duration, each has the time its spring takes to settle, with an easing
// close to that spring's curve.
//
// The design brief's springs, given as damping ratio and natural frequency
// (rad/s); with mass 1 the stiffness is the frequency squared.
//   soft    0.72 at 15: settles in about 0.6 s with 4% overshoot (most UI)
//   bounce  0.52 at 16: about 12% overshoot (snapping back, presses, keys)
//   panel   0.78 at 14: the shell's panels (pulldown, home, lock, windows)
QtObject {
    readonly property var soft: ({ stiffness: 225, damping: 0.72 })
    readonly property var bounce: ({ stiffness: 256, damping: 0.52 })
    readonly property var panel: ({ stiffness: 196, damping: 0.78 })
    // The same springs for Qt's SpringAnimation, which a Behavior needs:
    // it steps v += spring * diff - damping * v every 16 ms, so these were
    // fitted to give the overshoot and settling time above (soft 3.9% in
    // 0.46 s, panel 2.0%, bounce 12.1%).
    readonly property var qtSoft: ({ spring: 2.6, damping: 0.272 })
    readonly property var qtBounce: ({ spring: 4.1, damping: 0.266 })
    readonly property var qtPanel: ({ spring: 2.5, damping: 0.288 })
    // The names the code used before the brief's springs, kept on them.
    readonly property var spatialFast: bounce
    readonly property var spatialDefault: soft
    readonly property var spatialSlow: panel
    readonly property var effectsFast: ({ stiffness: 3800, damping: 1.0 })
    readonly property var effectsDefault: ({ stiffness: 1600, damping: 1.0 })
    readonly property var effectsSlow: ({ stiffness: 800, damping: 1.0 })

    // A1: Reduce motion turns spatial moves into quick cross-fades, takes
    // the overshoot out of every spring, stops press scaling and stretch
    // (rubber()) and the wallpaper's depth.
    // A2: Remove animations makes all of it instant.
    readonly property bool reduced: System.reducedMotion
    readonly property bool none: false

    // A critically damped spring's settling time to 0.1%, in ms:
    // (1 + w t) e^(-w t) = 0.001 at w t = 9.23.
    function settleMs(token) { return none ? 0 : Math.round(9.23 / Math.sqrt(token.stiffness) * 1000) }
    readonly property int effectsFastMs: settleMs(effectsFast)       // 150
    readonly property int effectsDefaultMs: settleMs(effectsDefault) // 231
    readonly property int effectsSlowMs: settleMs(effectsSlow)       // 326
    // The critically damped curve is steep at first and long in the tail;
    // OutExpo is the closest of Qt's easings.
    readonly property int effectsEasing: Easing.OutExpo

    // The token a spatial Spring really uses: no overshoot under Reduce
    // motion.
    function spatial(token) {
        return reduced ? { stiffness: token.stiffness, damping: Math.max(1, token.damping) } : token
    }

    // M6: list items arrive this far apart, the first eight only.
    readonly property int staggerMs: none ? 0 : 20
    function stagger(index) { return index < 8 ? index * staggerMs : 8 * staggerMs }

    // M4: iOS's rubber band. Pulled `over` past an edge, a view of `size`
    // moves this far.
    function rubber(over, size) {
        if (size <= 0 || reduced) return 0
        const s = over < 0 ? -1 : 1
        const p = Math.abs(over)
        return s * (1 - 1 / (p * 0.55 / size + 1)) * size
    }

    // K6: iOS's scroll deceleration, per millisecond after release.
    readonly property real deceleration: 0.998
}
