#!/usr/bin/env python3
"""Emergency from the power menu while unlocked (QA Q1).

The dialer comes to the front at once, not as a card in Recent apps. Left
in the background and the phone locked, waking it shows the lock screen:
a dialer that was not opened from the lock never takes it over, and the
lock screen is never left hidden behind nothing (the black screen).
"""

import sys
import time

from emulib import H, W, check, emu, expect, finish, home_icon, lock, shot, state, unlock, wait_state
from buttons import now, wait_log
from power import screen_on, wait_screen

S = W / 390


def emergency_from_menu(since):
    emu("key", "power:900")
    wait_log("wild.shell.buttons", "power-menu=true", since)
    time.sleep(0.6)
    # Same spot as buttons.py: the third row of the menu's card.
    card_top = round(H * 0.3) - 40 * S
    emu("tap", W - (16 + 132) * S, card_top + (38 + 56 * 2 + 28) * S)


def main():
    lock()
    emu("user", "pkill -x wild-phone; true", check=False)
    check("unlocks", unlock())
    time.sleep(1)

    # Any app, then home: Phone must not come back behind it.
    emu("tap", *home_icon("org.wildos.Settings"))
    expect("Settings opens", timeout=10, app="org.wildos.Settings", panel="none")
    emu("tap", W / 2, H - 6)
    expect("home", timeout=5, home=True, panel="none")

    since = now()
    emergency_from_menu(since)
    ok, s = wait_state(10, app="org.wildos.Phone", panel="none", locked=False)
    check("Emergency comes to the front, not into Recent apps", ok, f"shell says {s}")
    shot("emergency-1-front")

    # To the background, then off and on.
    emu("tap", W / 2, H - 6)
    expect("home again", timeout=5, home=True, panel="none")
    emu("key", "power")
    wait_screen(False, 5)
    since = now()
    emu("key", "power")
    wait_screen(True, 5)
    time.sleep(2)
    shot("emergency-2-wake")
    check("waking shows the lock screen", wait_state(3, locked=True)[0])
    check("the background dialer does not take over the lock screen",
          not wait_log("wild.shell.buttons", "over-lock call title=Emergency call", since, 3))
    check("the lock screen still answers a swipe", unlock())

    emu("user", "pkill -x wild-phone; true", check=False)
    return finish("emergency-unlocked")


if __name__ == "__main__":
    sys.exit(main())
