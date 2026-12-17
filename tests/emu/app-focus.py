#!/usr/bin/env python3
"""Apps learn when they leave the screen (D96).

Settings, started with Qt's Wayland logging, shows each window state it
applies. Home and the lock
screen covering it make it inactive; coming back to the front (a recent
apps card, unlocking) makes it active again. The live gestures and recent
cards still show the window as before. wild-compositor only: on stock
Phoc every window stays active, as before.
"""

import sys
import time

from emulib import H, W, check, emu, expect, finish, lock, state, unlock, wait_state

# Qt logs each xdg_toplevel state it applies; WindowActive is what apps
# see as Window.active.
LOG = "/tmp/focus.log"


def last_active():
    out = emu("sh", f"grep -a 'Applied pending xdg_toplevel configure' {LOG} | tail -n 1", check=False)
    line = out.strip().splitlines()[-1] if out.strip() else ""
    return None if "WindowState" not in line else "WindowActive" in line


def wait_active(want, timeout=6):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if last_active() is want:
            return True
        time.sleep(0.4)
    return False


def main():
    s = state()
    if s.get("wc") != "true":
        print("SKIP stock Phoc keeps every window active")
        return finish("app-focus")
    if not emu("sh", "command -v wild-settings", check=False).strip():
        print("SKIP no wild-settings to test with")
        return finish("app-focus")
    lock()
    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("app-focus")
    if state().get("home") != "true":
        emu("tap", W / 2, H - 6)
    expect("home", home=True, panel="none")

    emu("user", "pkill -x wild-settings; true", check=False)
    time.sleep(1)
    before = int(state().get("windows", "0"))
    emu("user", f"rm -f {LOG}; (QT_LOGGING_RULES=qt.qpa.wayland=true nohup wild-settings > {LOG} 2>&1 &)")
    ok, s = wait_state(10, windows=str(before + 1))
    check("the test window maps", ok, str(s))
    time.sleep(1.5)
    check("mapped under home, it is not active", wait_active(False))

    # To the front through recent apps (a live card).
    emu("swipe", W / 2, H - 6, W / 2, H - 6, "--ms", 900)
    expect("holding the home bar shows recent apps", panel="recents")
    check("a recent apps card does not make it active", last_active() is False)
    emu("tap", W / 2, H * 0.45)
    ok, s = wait_state(8, home=False, panel="none", live="none")
    check("tapping its card brings it to the front", ok, str(s))
    app = s.get("app", "")
    check("in front, it is active", wait_active(True))

    # A swipe that springs back keeps it in front and active.
    emu("swipe", W / 2, H - 6, W / 2, H - 50, "--ms", 400)
    time.sleep(1.5)
    ok, s = wait_state(4, home=False, panel="none", live="none")
    check("a short swipe springs back to it", ok, str(s))
    check("and it stays active", wait_active(True))

    emu("tap", W / 2, H - 6)
    expect("the home bar goes home", home=True, panel="none")
    check("under home, it is no longer active", wait_active(False))

    emu("swipe", W / 2, H - 6, W / 2, H - 6, "--ms", 900)
    expect("recent apps again", panel="recents")
    emu("tap", W / 2, H * 0.45)
    expect("back to it", timeout=8, home=False, panel="none", live="none")
    check("active again", wait_active(True))

    emu("user", "gdbus call --session --dest org.gnome.ScreenSaver --object-path "
                "/org/gnome/ScreenSaver --method org.gnome.ScreenSaver.Lock")
    wait_state(5, locked=True)
    check("under the lock screen, it is not active", wait_active(False))
    if unlock():
        ok, s = wait_state(6, home=False, app=app)
        check("unlocked, it is in front again", ok, str(s))
        check("and active", wait_active(True))

    emu("user", "pkill -x wild-settings; true", check=False)
    expect("home once it closes", timeout=8, home=True)
    return finish("app-focus")


if __name__ == "__main__":
    sys.exit(main())
