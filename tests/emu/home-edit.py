#!/usr/bin/env python3
"""Home customisation: the long-press menu on an app, and edit mode (hold
empty space, drag an app to a new place, Done), which is saved to
~/.config/wildos/home.conf.

Run against a guest whose home has at least two apps (the preview image
has Lollypop and Settings). The test swaps the first two apps on home and
leaves them swapped.
"""

import sys
import time

from emulib import H, W, check, emu, expect, finish, home_apps, home_icon, lock, state, unlock

CONF = "/home/wild/.config/wildos/home.conf"


def main():
    emu("sh", "rm -f /home/wild/.config/wildos/style.conf")
    lock()
    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("home-edit")
    expect("unlocking lands on home", home=True, panel="none", edit="false")

    s = state()
    first = home_apps(s)[0]
    check("home has at least two apps", len(first) >= 2, str(first))
    if len(first) < 2:
        return finish("home-edit")
    a, b = first[0], first[1]
    ax, ay = home_icon(a, s)
    bx, by = home_icon(b, s)

    emu("swipe", ax, ay, ax, ay, "--ms", 900)
    expect("holding an app opens its menu", menu=a, edit="false")
    emu("tap", W / 2, H * 0.85)
    expect("a tap outside closes the menu", menu="none", edit="false")

    emu("swipe", ax, ay, ax, ay, "--ms", 900)
    expect("the menu opens again", menu=a)
    emu("tap", W / 2, H * 0.85)
    expect("and closes again", menu="none")

    # Empty wallpaper below the grid.
    emu("swipe", W / 2, H * 0.78, W / 2, H * 0.78, "--ms", 900)
    expect("holding empty space starts edit mode", edit="true", menu="none")

    emu("swipe", ax, ay, bx + 10, by, "--ms", 900)
    time.sleep(1)
    order = home_apps()[0]
    check("dragging the first app past the second swaps them",
          order[:2] == [b, a], str(order))

    emu("tap", W - 62, 86)
    expect("Done ends edit mode", edit="false")
    conf = emu("sh", f"cat {CONF}", check=False)
    check("the new order is saved", f"pages={b} {a}" in conf, conf)

    emu("tap", W / 2, H - 6)
    expect("home bar on home keeps home", home=True, panel="none", edit="false")
    return finish("home-edit")


if __name__ == "__main__":
    sys.exit(main())
