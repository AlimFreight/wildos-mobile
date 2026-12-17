import QtQuick

// One spring, mass 1, moving `value` to `to`: the shell's Spring
// (wild-shell qml/Spring.qml) for apps. Bind what moves to `value`:
//
//     Spring { id: slide; token: Theme.springSoft; to: open ? 0 : -height }
//     y: slide.value
//
// A new `to` while it moves starts from where it is, at the speed it has
// (M2). A gesture drives it with follow() while the finger is down, which
// tracks the finger's speed, and release() hands that speed to the spring
// (M3). It solves the spring exactly for the time since the last change,
// so the motion is the same at 60 and 120 Hz and on a dropped frame, and it
// stops ticking once it settles (A6).
FrameAnimation {
    id: spring

    property var token: Theme.springSoft
    property real to: 0
    property real value: to
    // Units per second.
    property real velocity: 0
    // Close enough to rest: half a pixel suits positions; scales and
    // opacities want 0.001.
    property real precision: 0.5
    readonly property bool moving: running
    signal settled()

    // Puts it at `v` at once, at rest.
    function jump(v) {
        stop()
        value = v
        velocity = 0
        _t = 0
    }

    // The finger moves it: `v` now, with the speed worked out from the last
    // few moves.
    function follow(v) {
        stop()
        const now = Date.now()
        if (_lastAt > 0 && now > _lastAt) {
            const instant = (v - value) / ((now - _lastAt) / 1000)
            // Smoothed over about three moves, so one jittery event does not
            // decide the throw.
            velocity = now - _lastAt > 100 ? 0 : velocity * 0.4 + instant * 0.6
        }
        _lastAt = now
        value = v
    }

    // The finger lets go: on to `target` at the finger's speed, or at
    // `withVelocity` if given.
    function release(target, withVelocity) {
        _lastAt = 0
        if (withVelocity !== undefined) velocity = withVelocity
        if (to === target) _kick()
        else to = target
    }

    property real _x0: 0
    property real _v0: 0
    property real _t: 0
    property real _lastAt: 0

    onToChanged: _kick()

    function _kick() {
        if (Theme.motionScale === 0) {
            jump(to)
            settled()
            return
        }
        _x0 = value - to
        _v0 = velocity
        _t = 0
        if (Math.abs(_x0) < precision && Math.abs(_v0) < precision * 10) {
            jump(to)
            return
        }
        if (!running) start()
    }

    onTriggered: {
        // A frame longer than a tenth of a second (the phone was busy)
        // counts as one: the spring catches up rather than jumping.
        _t += Math.min(frameTime, 0.1)
        const tok = Theme.reducedMotion ? { stiffness: token.stiffness, damping: Math.max(1, token.damping) } : token
        const w = Math.sqrt(tok.stiffness)
        const z = tok.damping
        const t = _t
        let x, v
        if (z < 1) {
            const wd = w * Math.sqrt(1 - z * z)
            const e = Math.exp(-z * w * t)
            const c = Math.cos(wd * t), s = Math.sin(wd * t)
            x = e * (_x0 * c + (_v0 + z * w * _x0) / wd * s)
            v = e * (_v0 * c - (z * w * _v0 + w * w * _x0) / wd * s)
        } else if (z === 1) {
            const e = Math.exp(-w * t)
            const b = _v0 + w * _x0
            x = (_x0 + b * t) * e
            v = (_v0 - w * b * t) * e
        } else {
            const r = Math.sqrt(z * z - 1)
            const r1 = -w * (z - r), r2 = -w * (z + r)
            const c1 = (_v0 - r2 * _x0) / (r1 - r2)
            const c2 = _x0 - c1
            const e1 = Math.exp(r1 * t), e2 = Math.exp(r2 * t)
            x = c1 * e1 + c2 * e2
            v = c1 * r1 * e1 + c2 * r2 * e2
        }
        if (Math.abs(x) < precision && Math.abs(v) < precision * 10) {
            jump(to)
            settled()
            return
        }
        value = to + x
        velocity = v
    }
}
