#!/usr/bin/env python3
"""Opening an app from All apps: search for it, tap the result, and the
app comes up over home (home hides) rather than opening behind it. An app
started by something else comes forward too.

Uses Wild OS's Photos and Camera, or Clocks and Calendar on older images.
"""

import sys
import time

from emulib import H, W, check, emu, expect, finish, first_installed, lock, state, unlock

SCALE = W / 390
# Apps to search for, and to start from outside the shell, whichever the
# image has: Wild OS's own first, the GNOME ones on older images.
SEARCH = ["org.wildos.Photos", "org.wildos.Camera", "org.gnome.clocks"]
ELSEWHERE = ["org.wildos.Camera", "org.wildos.Messages", "org.gnome.Calendar"]


def open_from_all_apps(name):
    emu("swipe", W / 2, H * 0.7, W / 2, H * 0.25, "--ms", 300)
    expect("swipe up on home opens All apps", panel="apps")
    # The search field under the title, then the first result (Apps board v3).
    emu("tap", W / 2, (58 + 40 + 18 + 26) * SCALE)
    time.sleep(0.5)
    emu("type", name)
    time.sleep(1)
    emu("tap", (8 + 374 / 8) * SCALE, (58 + 40 + 18 + 52 + 18 + 18 + 4 + 6 + 30) * SCALE)


def main():
    lock()
    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("all-apps")
    expect("unlocking lands on home", home=True, panel="none")

    app, entry = first_installed(SEARCH)
    check("the image has an app to search for", app is not None)
    if not app:
        return finish("all-apps")
    name = entry["name"]

    open_from_all_apps(name)
    expect(f"tapping {name} opens it over home", timeout=12, home=False, panel="none")
    check(f"{name} is the app in front", state().get("app") != "", str(state()))

    emu("tap", W / 2, H - 6)
    expect("the home bar goes home", home=True, panel="none")
    # Phoc hands focus back to the app behind home just after; let it settle.
    time.sleep(1.5)

    open_from_all_apps(name)
    expect(f"{name}, already running, comes forward", timeout=12, home=False, panel="none")
    emu("tap", W / 2, H - 6)
    expect("and home again", home=True, panel="none")
    time.sleep(1.5)

    # Started by something other than the shell (here a command, as
    # Settings starts Welcome): it still comes out from behind home. It
    # must be a new window, so the app must not be running already.
    other, oentry = first_installed([a for a in ELSEWHERE if a != app])
    if other:
        binary = oentry["exec"].rsplit("/", 1)[-1]
        emu("user", f"pkill -x {binary}; true", check=False)
        time.sleep(2)
        emu("user", f"gio launch /usr/share/applications/{other}.desktop >/dev/null 2>&1 &")
        expect(f"{oentry['name']}, started elsewhere, comes forward", timeout=20, home=False,
               panel="none")
        emu("tap", W / 2, H - 6)
        expect("and home once more", home=True, panel="none")

    # Leave no windows behind for the suites after this one.
    for e in (entry, oentry):
        if e:
            emu("user", f"pkill -x {e['exec'].rsplit('/', 1)[-1]}; true", check=False)
    time.sleep(1)
    print(f"final state: {state()}")
    return finish("all-apps")


if __name__ == "__main__":
    sys.exit(main())
