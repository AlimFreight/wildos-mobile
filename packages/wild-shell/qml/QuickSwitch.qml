import QtQuick
import WildShell
import WildShell.Backend

// Quick switch: a sideways swipe along the home bar. Right brings the
// previous app, left goes back the other way, Android's order: the list is
// kept as it was at the first switch until the finger rests for a few
// seconds, so switching back and forth walks the same line of apps.
//
// On wild-compositor the two live windows slide across together under the
// finger (scaled a little, the wallpaper in the gap); on stock Phoc the
// switch happens on release. On home, a swipe right opens the last app.
Item {
    id: qs
    property var shell

    // The apps in switching order, and where the finger is in it.
    property var order: []
    property int pos: 0
    // The app the swipe would bring, or "".
    property string target: ""
    property int dir: 0
    property bool running: false

    readonly property bool liveOk: WindowControl.available
    readonly property real gap: Theme.u(16)

    property LiveWindow other: LiveWindow {
        screen: qs.shell ? qs.shell.live.screen : Qt.size(0, 0)
    }

    Timer {
        id: settle
        interval: 3000
        onTriggered: qs.order = []
    }

    function begin() {
        if (!shell || shell.locked || Windows.count === 0) return false
        settle.stop()
        if (shell.homeShown) {
            order = Windows.appIds()
            pos = -1
        } else {
            const now = Windows.appIds()
            if (order.length === 0 || order.indexOf(Windows.activeAppId) < 0
                    || order.some(id => now.indexOf(id) < 0) || now.some(id => order.indexOf(id) < 0)) {
                order = now
            }
            pos = Math.max(0, order.indexOf(Windows.activeAppId))
        }
        running = true
        target = ""
        dir = 0
        const s = shell
        // The vertical swipe took the window at the press; this one moves
        // it sideways instead.
        if (s.live.active) {
            s.live.release()
            s.liveState = ""
        }
        s.homeView.reveal = 0
        if (liveOk && !s.homeShown) {
            s.live.take(order[pos], s.homeWindow, s.homeBarWindow)
            s.liveState = "switch"
            s.gestureHome = true
        }
        return true
    }

    function targetFor(dx) {
        if (dx === 0) return ""
        const i = pos + (dx > 0 ? 1 : -1)
        return i >= 0 && i < order.length ? order[i] : ""
    }

    function threshold() { return (shell ? shell.homeWindow.width : 1) * 0.25 }

    function move(dx) {
        if (!running) return
        const t = targetFor(dx)
        const d = dx > 0 ? 1 : dx < 0 ? -1 : 0
        if (t !== target) {
            if (other.active) other.release()
            target = t
            if (t !== "" && liveOk && !shell.homeShown) {
                other.take(t, shell.homeWindow, shell.homeBarWindow)
            }
        }
        dir = d
        // Nothing that way: the window only gives a little.
        const x = t === "" ? dx * 0.25 : dx
        if (!liveOk || shell.homeShown) return
        const live = shell.live
        const g = live.geo
        const s = 1 - 0.08 * Math.min(1, Math.abs(x) / threshold())
        const y = g.y + g.height * (1 - s) / 2
        const cx = g.x + x + g.width * (1 - s) / 2
        live.set(cx, y, s, Theme.radiusCard * (1 - s) / 0.08, 1)
        if (other.active) {
            const og = other.geo
            other.set(cx - d * (og.width * s + gap), og.y + og.height * (1 - s) / 2, s,
                      Theme.radiusCard * (1 - s) / 0.08, 1)
        }
    }

    // vx in pixels a second.
    function end(dx, vx) {
        if (!running) return
        running = false
        // The bar took the whole screen for the swipe; back to its edge now,
        // or the next touch anywhere would land on it.
        shell.barInput()
        const t = target
        const fling = Math.abs(vx) > Theme.u(350) && Math.sign(vx) === Math.sign(dx)
        const go = t !== "" && (Math.abs(dx) > threshold() || fling)
        settle.restart()
        if (shell.homeShown) {
            target = ""
            if (go && dx > 0) shell.openApp(t, Qt.point(shell.homeWindow.width / 2, shell.homeWindow.height))
            return
        }
        if (!liveOk) {
            target = ""
            if (go) {
                pos = order.indexOf(t)
                Windows.activateApp(t)
            }
            return
        }
        const live = shell.live
        const g = live.geo
        if (go) {
            pos = order.indexOf(t)
            const d = dx > 0 ? 1 : -1
            live.throwTo(g.x + d * (g.width + gap), g.y, 1, 0, 1, null)
            other.throwTo(other.geo.x, other.geo.y, 1, 0, 1, () => finish(t))
            // Raised now, so it is already in front when the shell lets go.
            Windows.activateApp(t)
        } else {
            live.throwTo(g.x, g.y, 1, 0, 1, () => finish(""))
            if (other.active) {
                const og = other.geo
                other.throwTo(og.x - dir * (og.width + gap), og.y, 1, 0, 1, null)
            }
        }
    }

    function finish(raised) {
        other.release()
        shell.live.release()
        shell.liveState = ""
        shell.gestureHome = false
        target = ""
        shell.barInput()
        shell.homeIfNothingOpen()
    }
}
