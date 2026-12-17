#!/usr/bin/env python3
"""Android's behaviour inside Wild OS apps (Wild.Ui), checked in Settings:
stretch overscroll that springs back, pull to refresh, touch text
selection, and the Back key closing what is on top before the page.

Settings runs with Wild.Ui's trace on (wild.ui.trace) and the test reads
what it did from its log.
"""

import re
import sys
import time

from emulib import H, W, check, emu, expect, finish, lock, shot, unlock, wait_state

LOG = "/tmp/wild-ui-trace.log"


def trace():
    return emu("user", f"cat {LOG} 2>/dev/null", check=False)


def wait_trace(pattern, timeout=8, after=0):
    """Waits for a trace line matching pattern; returns the match or None.
    after skips that many earlier matches."""
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        found = re.findall(pattern, trace())
        if len(found) > after:
            return found[after]
        time.sleep(0.4)
    return None


def count(pattern):
    return len(re.findall(pattern, trace()))


def swipe(x1, y1, x2, y2, ms):
    emu("swipe", x1, y1, x2, y2, "--ms", ms)


def main():
    lock()
    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("in-app")

    # The shell's own app environment, plus the trace.
    emu("user", f"rm -f {LOG}; setsid env QT_LOGGING_RULES=wild.ui.trace.info=true "
                "XDG_CURRENT_DESKTOP=Wild:Phosh:GNOME QT_WAYLAND_DISABLE_WINDOWDECORATION=1 "
                "QT_QPA_PLATFORM=wayland QT_FORCE_STDERR_LOGGING=1 "
                "QT_MESSAGE_PATTERN='%{time process} %{category}: %{message}' "
                f"wild-settings --page updates > {LOG} 2>&1 < /dev/null &")
    ok, _ = wait_state(10, home=False, app="org.wildos.Settings")
    check("Settings opens on Updates", ok)
    # Let the window finish coming forward before the first gesture.
    time.sleep(4)
    # The pointer has to enter the new window before a press counts (Phoc
    # drops a press that lands before the enter); a tap on empty space does it.
    emu("tap", W / 2, H * 0.85)
    time.sleep(0.5)

    # A slow drag down past the top: the page stretches and springs back,
    # and as it is a refreshable page it also refreshes.
    swipe(W / 2, H * 0.3, W / 2, H * 0.75, 900)
    peak = wait_trace(r"overscroll peak=([0-9.]+) settled")
    check("dragging past the top stretches the page", peak is not None and float(peak) > 0.02,
          f"peak {peak}")
    check("pulling down far enough refreshes", wait_trace(r"refresh started") is not None)
    shot("in-app-after-pull")

    # A quick flick into the top stretches it too, then it settles.
    before = count(r"overscroll peak=")
    swipe(W / 2, H * 0.35, W / 2, H * 0.6, 90)
    check("a flick into the edge stretches and settles",
          wait_trace(r"overscroll peak=([0-9.]+) settled", after=before) is not None)

    # Back pops Updates to the Settings home page.
    emu("key", "ac_back")
    check("Back pops the page", wait_trace(r"back page depth=1") is not None)
    time.sleep(1)

    # Text selection in the search field.
    sx, sy = W / 2, 257
    emu("tap", sx, sy)
    time.sleep(0.5)
    emu("type", "wifi network")
    time.sleep(0.6)
    swipe(170, sy, 170, sy, 900)
    word = wait_trace(r'selection long-press start=\d+ end=\d+ text="([^"]*)"')
    check("long-press selects the word under the finger", word in ("wifi", "network"), f"got {word!r}")
    shot("in-app-selection")

    emu("key", "ac_back")
    check("Back puts the selection away first", wait_trace(r"back selection") is not None)

    emu("tap", 100, sy, "--count", 2)
    word = wait_trace(r'selection double-tap start=\d+ end=\d+ text="([^"]*)"')
    check("double-tap selects a word", word in ("wifi", "network"), f"got {word!r}")
    emu("key", "ac_back")
    wait_trace(r"back selection", after=1)

    # Back on the first page leaves the app, as on Android.
    emu("key", "ac_back")
    check("Back on the first page closes the app", wait_trace(r"back root") is not None)
    expect("home comes back", timeout=6, home=True)
    return finish("in-app")


if __name__ == "__main__":
    sys.exit(main())
