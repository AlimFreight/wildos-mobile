#!/usr/bin/env python3
"""The lock screen holds against every edge swipe, and only the PIN opens it.

A swipe up from the bottom edge used to reach home through the home bar and
open All apps over the lock.
"""

import sys
import time

from emulib import H, W, check, emu, expect, finish, lock, state


def logind_locked():
    return emu("sh", "loginctl show-session $(loginctl list-sessions --no-legend | "
                     "awk '$4 == \"seat0\" {print $1; exit}') -p LockedHint --value",
               check=False).splitlines()[-1].strip() == "yes"


def keyboard_visible():
    # The keyboard's trace (wild.keyboard.state), switched on in development
    # images. No keyboard running counts as not visible.
    out = emu("sh", "journalctl -b --no-pager -o cat _COMM=wild-keyboard "
                    "| grep 'wild.keyboard.state' | tail -n 1", check=False)
    return "visible=true" in out


def main():
    lock()
    expect("locking from D-Bus locks the shell", locked=True, panel="none")
    check("logind is told the session is locked", logind_locked())

    swipes = {
        "bottom edge up": (W / 2, H - 4, W / 2, H * 0.3),
        "top-left edge down": (60, 2, 60, H * 0.6),
        "top-right edge down": (W - 60, 2, W - 60, H * 0.6),
        "left edge across": (2, H / 2, W * 0.8, H / 2),
    }
    for name, (x1, y1, x2, y2) in swipes.items():
        emu("swipe", x1, y1, x2, y2, "--ms", 300)
        time.sleep(1.5)
        s = state()
        check(f"{name}: still locked, nothing opened",
              s.get("locked") == "true" and s.get("panel") == "none", str(s))
        lock()

    emu("swipe", W / 2, H * 0.7, W / 2, H * 0.3, "--ms", 300)
    time.sleep(1.2)
    # The PIN pad has its own keys; the on-screen keyboard must stay away.
    # A tap on the page must not raise it either.
    emu("tap", W / 2, H * 0.12)
    time.sleep(1.5)
    check("the PIN page shows no on-screen keyboard", not keyboard_visible())
    emu("type", "000000")
    time.sleep(2.5)
    expect("a wrong PIN keeps it locked", locked=True)
    emu("type", "123456")
    expect("the right PIN unlocks", timeout=8, locked=False)
    check("logind is told the session is unlocked", not logind_locked())
    return finish("lock-screen")


if __name__ == "__main__":
    sys.exit(main())
