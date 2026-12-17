#!/usr/bin/env python3
"""System Back from either side edge (docs/gestures.md, D66).

wild-compositor takes a swipe that starts in the shell's edge zone over an
app and moves inwards, hands it to whoever claimed the edges
(wild_edge_swipe_v1), and delivers Back to the app when asked (send_back).
The compositor reports each step in its wild-input log domain, which this
test switches on through Phoc's DebugControl.

The claimer is the shell once it handles the gesture; until then the test
uses wild-gesture-test (wild-compositor-demos) if it is installed, and is
skipped otherwise. On stock Phoc there is nothing to test.
"""

import sys
import time

from emulib import H, W, check, emu, expect, finish, home_apps, home_icon, lock, state, unlock

DOMAINS = '<["wild-input","wild-surface-control"]>'


def log_domains():
    emu("user", "gdbus call --session --dest mobi.phosh.Phoc.DebugControl "
                "--object-path /mobi/phosh/Phoc/DebugControl "
                "--method org.freedesktop.DBus.Properties.Set "
                f"mobi.phosh.Phoc.DebugControl LogDomains '{DOMAINS}'", check=False)


def now():
    return emu("sh", "date +%s.%N").splitlines()[-1].strip()


def compositor_log(since):
    return emu("sh", f"journalctl -b --no-pager -o cat --since @{since} "
                     "GLIB_DOMAIN=wild-input + GLIB_DOMAIN=wild-surface-control", check=False)


def wait_log(since, text, timeout=4):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if text in compositor_log(since):
            return True
        time.sleep(0.4)
    return False


def main():
    if "wild-compositor" not in emu("sh", "pgrep -a wild-compositor || true", check=False):
        print("SKIP the session runs stock Phoc")
        return finish("back")

    log_domains()
    started = now()
    lock()
    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("back")
    if state().get("home") != "true":
        emu("tap", W / 2, H - 6)
    expect("home, after unlocking", home=True, panel="none")

    # The shell claims the edges when it unlocks (D65). wild-gesture-test,
    # when installed, claims them only if nothing else holds them: it
    # prints "cancel" at once when the shell already does.
    claimed = "edge swipes claimed" in compositor_log(started)
    helper = False
    if "wild-gesture-test" in emu("sh", "ls /usr/bin/wild-gesture-test 2>/dev/null || true", check=False):
        emu("user", "pkill -x wild-gesture-te; setsid wild-gesture-test > /tmp/back-test.log 2>&1 "
                    "< /dev/null &")
        time.sleep(1.5)
        helper = "cancel" not in emu("sh", "cat /tmp/back-test.log", check=False)
        claimed = claimed or helper
    if not claimed:
        print("SKIP nothing claims the edges (the shell does not handle Back, "
              "and wild-compositor-demos is not installed)")
        return finish("back")

    s = state()
    first = home_apps(s)[0]
    target = "org.wildos.Settings" if "org.wildos.Settings" in first else first[-1]
    x, y = home_icon(target, s)
    emu("tap", x, y)
    expect("an app opens", timeout=12, home=False, panel="none")
    app = state().get("app", "")

    for side, x1, x2 in (("left", 2, 170), ("right", W - 2, W - 170)):
        since = now()
        emu("swipe", x1, H / 2, x2, H / 2 + 6, "--ms", 350)
        check(f"a swipe in from the {side} edge is taken from the app",
              wait_log(since, f"edge swipe from the {side} edge taken from {app}"),
              compositor_log(since))
        check(f"and Back reaches the app ({side})",
              wait_log(since, f"back sent to {app}"), compositor_log(since))
        time.sleep(1)
        # Back may have closed the app's last page; open it again for the next side.
        if state().get("home") == "true":
            emu("tap", x, y)
            expect("the app opens again", timeout=12, home=False, panel="none")

    # A vertical drag that starts at the edge stays with the app.
    since = now()
    emu("swipe", 6, H * 0.6, 8, H * 0.35, "--ms", 400)
    time.sleep(1)
    check("a vertical drag from the edge is not taken",
          "taken" not in compositor_log(since), compositor_log(since))

    if helper:
        emu("user", "pkill -x wild-gesture-te || true", check=False)
    return finish("back")


if __name__ == "__main__":
    sys.exit(main())
