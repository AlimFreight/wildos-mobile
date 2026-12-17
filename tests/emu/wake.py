#!/usr/bin/env python3
"""Emulator images wake on any input.

The VM window has no power key, so on qemu images (WILD_WAKE_ON_INPUT=1 in
the shell's qemu.conf drop-in) a tap or a key wakes a screen that is off.
Phones keep to the power key; this test only runs where the flag is set.
"""

import sys
import time

from emulib import H, W, check, emu, finish, lock, shot, wait_state
from power import output_enabled, screen_on, wait_screen


def main():
    env = emu("sh", "xargs -0 -n 1 < /proc/$(pgrep -x wild-shell | head -n 1)/environ | grep WILD_WAKE",
              check=False)
    if "WILD_WAKE_ON_INPUT=1" not in env:
        print("SKIP the shell runs without WILD_WAKE_ON_INPUT=1 (not an emulator image)")
        return finish("wake")
    lock()
    if screen_on() is False:
        emu("key", "power")
        wait_screen(True, 5)
    emu("key", "power")
    check("the power key turns the screen off", wait_screen(False, 5))
    check("the display is off", not output_enabled())
    # Past the arming time, so the tap is new input rather than the key.
    time.sleep(2)
    emu("tap", W / 2, H / 2)
    check("a tap wakes the screen", wait_screen(True, 5))
    check("the display is on", output_enabled())
    check("to the lock screen", wait_state(3, locked=True)[0])
    shot("wake-after-tap")
    time.sleep(1)
    check("and it stays on", screen_on() is True)
    return finish("wake")


if __name__ == "__main__":
    sys.exit(main())
