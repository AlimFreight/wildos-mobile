#!/usr/bin/env python3
"""Live app windows (wild-compositor, D48): opening an app, the swipe home
and recent apps move the real window when the compositor offers
wild-surface-control (wc=true in the shell's trace), and fall back to the
launch card on stock Phoc (wc=false). The test checks whichever path the
running compositor should take.
"""

import sys
import time

from emulib import H, W, check, emu, expect, finish, home_apps, home_icon, lock, state, unlock


def main():
    lock()
    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("live-windows")
    # An earlier test may have left an app open behind the lock.
    if state().get("home") != "true":
        emu("tap", W / 2, H - 6)
    expect("home, after unlocking", home=True, panel="none")

    s = state()
    want = "window" if s.get("wc") == "true" else "card"
    print(f"compositor offers live windows: {s.get('wc')}; expecting the {want} path")

    first = home_apps(s)[0]
    target = "org.gnome.Settings" if "org.gnome.Settings" in first else first[-1]
    x, y = home_icon(target, s)

    emu("tap", x, y)
    expect("tapping an app opens it", timeout=12, home=False, panel="none")
    check(f"the app opened through the {want} path", state().get("transition") == want, str(state()))

    # A slow swipe from the bottom edge, past a fifth of the screen.
    emu("swipe", W / 2, H - 6, W / 2, H * 0.45, "--ms", 700)
    expect("swiping up from the bottom edge goes home", timeout=6, home=True, panel="none")
    check(f"the swipe home used the {want} path", state().get("transition") == want, str(state()))
    expect("the window is handed back once home", timeout=4, live="none")

    # A short swipe that stops low springs back to the app.
    emu("tap", x, y)
    expect("the app opens again", timeout=12, home=False, panel="none")
    if want == "window":
        emu("swipe", W / 2, H - 6, W / 2, H - 50, "--ms", 400)
        time.sleep(1.5)
        expect("a short swipe springs back to the app", timeout=4, home=False, panel="none", live="none")

    # Swipe up and hold: recent apps.
    emu("swipe", W / 2, H - 6, W / 2, H - 6, "--ms", 900)
    expect("holding the home bar shows recent apps", panel="recents")
    emu("tap", W / 2, H * 0.45)
    expect("tapping the card returns to the app", timeout=6, home=False, panel="none", live="none")

    emu("tap", W / 2, H - 6)
    expect("and home", home=True, panel="none")
    time.sleep(0.5)
    print(f"final state: {state()}")
    return finish("live-windows")


if __name__ == "__main__":
    sys.exit(main())
