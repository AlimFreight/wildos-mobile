#!/usr/bin/env python3
"""Getting around: open an app, go home, All apps, the pull-down (quick
strip and notifications, then the full quick controls) and recent apps,
using the gestures a person would.

Input is the emulator's pointer, as when using the emulator window with a
mouse; edge swipes therefore leave the thin edge bars early, as a mouse does.
"""

import sys
import time

from emulib import H, W, emu, expect, finish, home_apps, home_icon, lock, state, unlock


def swipe(x1, y1, x2, y2, ms=300):
    emu("swipe", x1, y1, x2, y2, "--ms", ms)


def main():
    lock()
    expect("starts locked", locked=True)
    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("navigation")
    expect("unlocking lands on home", home=True, panel="none")

    swipe(W / 2, H * 0.7, W / 2, H * 0.25)
    expect("swipe up on home opens All apps", panel="apps")
    swipe(W / 2, H * 0.3, W / 2, H * 0.8)
    expect("swipe down on All apps closes it", panel="none", home=True)

    # Settings is on the home grid in the preview image; the shell reports
    # where the grid is, as widgets move it.
    first = home_apps()[0]
    target = "org.gnome.Settings" if "org.gnome.Settings" in first else first[-1]
    sx, sy = home_icon(target)
    emu("tap", sx, sy)
    expect("tapping Settings opens it", timeout=10, home=False, panel="none",
           **({"app": target} if target == "org.gnome.Settings" else {}))

    swipe(W / 2, H - 6, W / 2, H * 0.6, 200)
    expect("swipe up on the home bar goes home", home=True, panel="none")

    emu("tap", sx, sy)
    expect("Settings opens again from home", timeout=10, home=False, panel="none")
    emu("tap", W / 2, H - 6)
    expect("a tap on the home bar goes home", home=True, panel="none")

    emu("tap", sx, sy)
    expect("Settings opens a third time", timeout=10, home=False, panel="none")
    swipe(W / 2, H - 6, W / 2, H - 6, 700)
    expect("holding the home bar shows recent apps", panel="recents")
    emu("tap", W / 2, H - 6)
    expect("the home bar leaves recent apps for home", home=True, panel="none")

    # One pull-down for the whole top edge (D58): the quick strip with
    # notifications, then the full quick controls with a second pull.
    swipe(70, 4, 70, H * 0.6)
    expect("pulling down on the left opens the pull-down", panel="shade")
    swipe(W / 2, H * 0.8, W / 2, H * 0.2)
    expect("swiping up closes it", panel="none")

    swipe(W - 70, 4, W - 70, H * 0.6)
    expect("pulling down on the right opens the same pull-down", panel="shade")
    swipe(W / 2, H * 0.35, W / 2, H * 0.85)
    expect("pulling down again opens the full quick controls", panel="controls")
    swipe(W / 2, H * 0.9, W / 2, H * 0.4)
    expect("swiping up folds them back first", panel="shade")
    swipe(W / 2, H * 0.8, W / 2, H * 0.2)
    expect("and swiping up again closes it", panel="none")

    # Fast flicks: the pointer is out of the thin edge bars before the drag
    # has started, which once turned a swipe home into Recent apps.
    swipe(W / 2, 4, W / 2, H * 0.6, 80)
    expect("a fast pull opens the pull-down", panel="shade")
    swipe(W / 2, H * 0.8, W / 2, H * 0.2)
    expect("and it closes again", panel="none")
    emu("tap", sx, sy)
    expect("Settings opens for the fast swipe", timeout=10, home=False, panel="none")
    swipe(W / 2, H - 6, W / 2, H * 0.5, 80)
    expect("a fast swipe up on the home bar goes home", home=True, panel="none")

    time.sleep(0.5)
    print(f"final state: {state()}")
    return finish("navigation")


if __name__ == "__main__":
    sys.exit(main())
