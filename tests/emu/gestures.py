#!/usr/bin/env python3
"""Android gesture parity, the shell's share (docs/gestures.md).

Pull down anywhere on home for the pull-down; double-tap empty home or
lock screen space to turn the screen off; sideways along the home bar to
switch apps; long-press a recent app card for App info and Close; Back
from the side edges where the compositor offers it (wild-compositor's
wild_edge_swipe_v1). The emulator has one pointer and no accelerometer, so
the two-finger pull and the rotate button are driven through the shell's
development hooks (TestHooks, WILD_SHELL_TEST=1 on qemu images): what is
tested there is what the shell does with the gesture, not the touch itself.
"""

import re
import sys
import time

from emulib import H, W, check, emu, expect, finish, home_apps, home_icon, lock, shot, state, unlock, wait_state

SCALE = W / 390


def journal(ident, pattern, since):
    out = emu("sh", f"journalctl --no-pager -o cat --since @{since:.0f} _COMM=wild-shell "
                    f"| grep '{ident}' | tail -n 20", check=False)
    return [l for l in out.splitlines() if re.search(pattern, l)]


def guest_now():
    return float(emu("sh", "date +%s").splitlines()[-1])


def screen_went_off(since, timeout=5):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if journal("wild.shell.power", "screen off", since):
            return True
        time.sleep(0.5)
    return False


def wake():
    emu("key", "power")
    time.sleep(1.5)


def open_from_home(app_id):
    s = state()
    emu("tap", *home_icon(app_id, s))
    return wait_state(12, home=False, panel="none", app=app_id)[0]


def hook(method, *args):
    arg = " ".join(f"'{a}'" for a in args)
    emu("user", "gdbus call --session --dest org.wildos.Shell.Test --object-path /org/wildos/Shell/Test "
                f"--method org.wildos.Shell.Test.{method} {arg}")


def wait_journal(ident, pattern, since, timeout=6):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if journal(ident, pattern, since):
            return True
        time.sleep(0.5)
    return False


def two_fingers_and_rotation():
    emu("user", "pkill -x wild-settings; true", check=False)
    if state().get("home") != "true":
        emu("tap", W / 2, H - 6)
    expect("home, for the two-finger pull", timeout=8, home=True, panel="none")
    hook("TwoFingerPull")
    expect("a two-finger pull opens the full controls at once", panel="controls")
    emu("swipe", W / 2, H * 0.9, W / 2, H * 0.7, "--ms", 80)
    emu("swipe", W / 2, H * 0.8, W / 2, H * 0.6, "--ms", 80)
    expect("and they close", timeout=6, panel="none")

    # Rotation locked (the default): turning the phone offers the button,
    # which turns the app; the shell itself always comes back upright.
    if not open_from_home("org.wildos.Settings"):
        check("Settings opens for the rotation test", False)
        return
    t = guest_now()
    hook("SetOrientation", "left-up")
    check("turning the phone offers the rotate button",
          wait_journal("wild.shell.rotation", "offering left-up", t))
    emu("tap", W - (16 + 22) * SCALE, H - (24 + 16 + 22) * SCALE)
    check("the button turns the screen", wait_journal("wild.shell.rotation", "rotating to left-up", t))
    check("and the compositor applied it", wait_journal("wild.shell.rotation", "rotation applied", t))
    t = guest_now()
    hook("SetOrientation", "normal")
    lock()
    check("locking turns the screen upright again",
          wait_journal("wild.shell.rotation", "rotating to normal", t))
    hook("SetOrientation", "")
    unlock()
    expect("unlocked again after the rotation test", locked=False)


def main():
    # The compositor's own account of edge swipes, for when Back fails.
    emu("user", "gdbus call --session --dest mobi.phosh.Phoc.DebugControl "
                "--object-path /mobi/phosh/Phoc/DebugControl "
                "--method org.freedesktop.DBus.Properties.Set "
                "mobi.phosh.Phoc.DebugControl LogDomains '<[\"wild-input\"]>'", check=False)
    lock()

    # Double-tap the lock screen's empty face: the screen goes off.
    t = guest_now()
    emu("tap", W / 2, H * 0.45, "--count", 2)
    check("a double tap on the lock screen turns the screen off", screen_went_off(t))
    wake()
    expect("it wakes locked", locked=True)

    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("gestures")
    if state().get("home") != "true":
        emu("tap", W / 2, H - 6)
    expect("home, after unlocking", home=True, panel="none")

    # Pull down on home's empty space, under the finger, and a fast flick.
    emu("swipe", W / 2, H * 0.5, W / 2, H * 0.85, "--ms", 500)
    expect("pulling down on home opens the pull-down", panel="shade")
    emu("swipe", W / 2, H * 0.8, W / 2, H * 0.2)
    expect("and it closes", panel="none")
    emu("swipe", W / 2, H * 0.5, W / 2, H * 0.62, "--ms", 80)
    expect("a fast flick down on home opens it too", panel="shade")
    emu("swipe", W / 2, H * 0.8, W / 2, H * 0.2)
    expect("and it closes again", panel="none")
    emu("swipe", W / 2, H * 0.5, W / 2, H * 0.53, "--ms", 400)
    expect("a short slow pull lets it go back up", panel="none")

    # Double-tap home's empty space.
    t = guest_now()
    emu("tap", W / 2, H * 0.6, "--count", 2)
    check("a double tap on empty home turns the screen off", screen_went_off(t))
    wake()
    expect("it wakes to the lock screen", locked=True)
    if not unlock():
        expect("unlocks again", locked=False)
        return finish("gestures")
    expect("back on home", home=True, panel="none")

    apps = [a for a in home_apps()[0] if a.startswith("org.wildos.") or a == "org.gnome.Settings"]
    if len(apps) < 2:
        print(f"SKIP app gestures: home has {home_apps()[0]}, two apps are needed")
        return finish("gestures")
    first, second = apps[0], apps[1]
    check(f"{first} opens", open_from_home(first))
    emu("tap", W / 2, H - 6)
    expect("home", home=True, panel="none")
    check(f"{second} opens", open_from_home(second))

    # Quick switch along the home bar: right for the previous app, left to
    # come back.
    emu("swipe", W * 0.25, H - 6, W * 0.85, H - 6, "--ms", 400)
    ok, s = wait_state(6, home=False, app=first, live="none")
    check(f"sideways right along the home bar switches to {first}", ok, str(s))
    emu("swipe", W * 0.85, H - 6, W * 0.25, H - 6, "--ms", 400)
    ok, s = wait_state(6, home=False, app=second, live="none")
    check(f"and left comes back to {second}", ok, str(s))
    emu("swipe", W * 0.5, H - 6, W * 0.58, H - 6, "--ms", 400)
    ok, s = wait_state(4, home=False, app=second, live="none")
    check("a short sideways swipe stays", ok, str(s))

    # Back from the left edge, where the compositor takes edge swipes.
    since = guest_now() - 600
    claimed = journal("wild.shell.back", "edges claimed", since)
    if claimed:
        t = guest_now()
        emu("swipe", 1, H * 0.45, W * 0.55, H * 0.45, "--ms", 400)
        time.sleep(1.5)
        sent = journal("wild.shell.back", r"sent (back|escape)", t)
        check("a swipe in from the left edge sends Back", bool(sent), "no back_sent")
        expect("the window is handed back after Back", timeout=4, live="none")
        t = guest_now()
        emu("swipe", 1, H * 0.45, W * 0.08, H * 0.45, "--ms", 400)
        time.sleep(1.5)
        check("a short edge swipe does not", not journal("wild.shell.back", "sent", t))
    else:
        print("SKIP back: the compositor does not offer edge swipes (wild_edge_swipe_v1)")

    # Recent apps: long-press a card for its menu.
    if state().get("home") == "true":
        open_from_home(second)
    emu("swipe", W / 2, H - 6, W / 2, H - 6, "--ms", 900)
    expect("holding the home bar shows recent apps", panel="recents")
    before = int(state().get("windows", "0"))
    emu("swipe", W / 2, H * 0.45, W / 2, H * 0.45, "--ms", 1100)
    time.sleep(0.8)
    shot("gestures-recents-menu")
    # Close, the second row of the menu over the card's name.
    emu("tap", W / 2, (150 - 8 - 1 - 25) * SCALE)
    ok, s = wait_state(6, windows=str(before - 1))
    check("Close in a card's long-press menu closes that app", ok, str(s))
    expect("recent apps stay open", panel="recents")
    if before - 1 > 0:
        emu("swipe", W / 2, H * 0.45, W / 2, H * 0.45, "--ms", 1100)
        time.sleep(0.8)
        emu("tap", W / 2, (150 - 8 - 1 - 50 - 25) * SCALE)
        ok, s = wait_state(12, home=False, panel="none")
        check("App info in the menu opens Settings", ok and "Settings" in s.get("app", ""), str(s))

    hooks = "org.wildos.Shell.Test" in emu("user", "gdbus call --session --dest org.freedesktop.DBus "
                                                   "--object-path /org/freedesktop/DBus "
                                                   "--method org.freedesktop.DBus.ListNames", check=False)
    if hooks:
        two_fingers_and_rotation()
    else:
        print("SKIP two-finger pull and rotation: no TestHooks (WILD_SHELL_TEST=1 is not set)")

    # The home bar's touch area is the full width and 32pt tall: a swipe
    # that starts a little above the bottom goes home, and so does a slow,
    # steady one (a pause, not slowness, means Recent apps).
    emu("user", "pkill -x wild-settings; true", check=False)
    if state().get("home") != "true":
        emu("tap", W / 2, H - 6)
    expect("home before the home bar checks", timeout=8, home=True, panel="none")
    if open_from_home("org.wildos.Settings"):
        emu("swipe", W * 0.85, H - 26 * SCALE, W * 0.85, H * 0.45, "--ms", 500)
        expect("a swipe from 26pt above the bottom, off the pill, goes home", timeout=6, home=True, panel="none")
    if open_from_home("org.wildos.Settings"):
        emu("swipe", W / 2, H - 6, W / 2, H * 0.4, "--ms", 1600)
        expect("a slow, steady swipe goes home, not to Recent apps", timeout=6, home=True, panel="none")
    # Emulator images: the Super key is Home.
    env = emu("sh", "xargs -0 -n 1 < /proc/$(pgrep -x wild-shell | head -n 1)/environ | grep -E 'WILD_(WAKE_ON_INPUT|SHELL_TEST)=1'",
              check=False)
    if env.strip() and open_from_home("org.wildos.Settings"):
        emu("key", "meta_l")
        expect("the Super key goes home", timeout=6, home=True, panel="none")

    # On home, sideways right opens the last app.
    emu("user", "pkill -x wild-settings; pkill -x gnome-control-center; true", check=False)
    if state().get("home") != "true":
        emu("tap", W / 2, H - 6)
    expect("home before the last test", timeout=8, home=True, panel="none")
    if int(state().get("windows", "0")) > 0:
        emu("swipe", W * 0.25, H - 6, W * 0.85, H - 6, "--ms", 400)
        expect("on home, sideways right opens the last app", timeout=10, home=False, panel="none")
        emu("tap", W / 2, H - 6)
        expect("and home", home=True, panel="none")

    time.sleep(0.5)
    print(f"final state: {state()}")
    return finish("gestures")


if __name__ == "__main__":
    sys.exit(main())
