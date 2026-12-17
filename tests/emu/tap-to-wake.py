#!/usr/bin/env python3
"""Double-tap with the screen off (docs/gestures.md, D66).

With every output powered off, wild-compositor gives no touch or pointer
input to any client and reports a double tap to the shell
(wild_surface_control_manager_v1.wake_double_tap). This test checks that
the compositor saw the double tap and that a single tap is not one. Whether
the screen then comes on is the shell's Tap to wake setting; it is checked
only when the shell reports handling it.

On emulator images with WILD_WAKE_ON_INPUT=1 (D62) any input wakes the
screen, so the single tap is checked only where that flag is off.
"""

import sys
import time

from emulib import H, W, check, emu, finish, lock
from power import wait_screen, screen_on

DOMAINS = '<["wild-input","wild-surface-control"]>'


def now():
    return emu("sh", "date +%s.%N").splitlines()[-1].strip()


def compositor_log(since):
    return emu("sh", f"journalctl -b --no-pager -o cat --since @{since} GLIB_DOMAIN=wild-input",
               check=False)


def screen_off():
    if screen_on() is not False:
        emu("key", "power")
    return wait_screen(False, 5)


def main():
    if "wild-compositor" not in emu("sh", "pgrep -a wild-compositor || true", check=False):
        print("SKIP the session runs stock Phoc")
        return finish("tap-to-wake")

    emu("user", "gdbus call --session --dest mobi.phosh.Phoc.DebugControl "
                "--object-path /mobi/phosh/Phoc/DebugControl "
                "--method org.freedesktop.DBus.Properties.Set "
                f"mobi.phosh.Phoc.DebugControl LogDomains '{DOMAINS}'", check=False)
    env = emu("sh", "tr '\\0' '\\n' < /proc/$(pgrep -x wild-shell | head -n 1)/environ", check=False)
    wake_on_input = "WILD_WAKE_ON_INPUT=1" in env

    lock()
    check("the power key turns the screen off", screen_off())
    # Past the shell's arming time, so the taps are new input.
    time.sleep(2)

    if not wake_on_input:
        since = now()
        emu("tap", W / 2, H / 2)
        time.sleep(1)
        check("a single tap is not a double tap", "double tap" not in compositor_log(since),
              compositor_log(since))
        check("and the screen stays off", screen_on() is False)

    since = now()
    emu("tap", W / 2, H * 0.6, "--count", 2)
    time.sleep(1)
    seen = "while the screen was off" in compositor_log(since)
    if wake_on_input and not seen:
        # The first tap already woke the screen, so the second one was an
        # ordinary tap; the double tap itself cannot be checked here.
        check("the screen woke on the first tap (WILD_WAKE_ON_INPUT)", screen_on() is True)
    else:
        check("a double tap with the screen off reaches the compositor", seen,
              compositor_log(since))

    # Leave the phone awake for the next suite.
    if screen_on() is False:
        emu("key", "power")
        wait_screen(True, 5)
    return finish("tap-to-wake")


if __name__ == "__main__":
    sys.exit(main())
