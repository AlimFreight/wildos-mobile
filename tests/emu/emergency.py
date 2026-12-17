#!/usr/bin/env python3
"""Emergency information over the lock screen.

With contacts and medical details saved in Settings > Safety and emergency
(emergency.conf) and allowed on the lock screen, the power menu's Emergency
opens the emergency dialer over the lock, and its information button shows
them without an unlock. With showOnLockScreen off, the button is not there.
"""

import sys
import time

from emulib import H, W, check, emu, finish, lock, shot, wait_state
from buttons import now, wait_log
from power import screen_on, wait_screen

S = W / 390
CONF = "/home/wild/.config/wildos/emergency.conf"
CARD_TOP = round(H * 0.3) - 40 * S
EMERGENCY_ROW = (W - (16 + 132) * S, CARD_TOP + (38 + 56 * 2 + 28) * S)
# The dialer's header: info button 16pt in from the right, 54pt down.
INFO_BUTTON = (W - (16 + 22) * S, (54 + 22) * S)


def phone_log(since):
    return emu("sh", f"journalctl -b --no-pager -o cat --since @{since} | grep 'emergency information'", check=False)


def open_emergency():
    since = now()
    emu("key", "power:900")
    wait_log("wild.shell.buttons", "power-menu=true", since)
    time.sleep(0.6)
    emu("tap", *EMERGENCY_ROW)
    return wait_log("wild.shell.buttons", "over-lock call title=Emergency call", since, 10)


def main():
    emu("user", f"mkdir -p ~/.config/wildos && printf '[General]\\n"
                "contacts=Mum|+447700900200, Alex|+447700900201\\nshowOnLockScreen=true\\n"
                "[medical]\\nname=Sam\\nbloodType=O+\\nallergies=Penicillin\\nmedications=None\\n"
                f"organDonor=true\\n' > {CONF}")
    lock()
    emu("key", "esc")
    if screen_on() is False:
        emu("key", "power")
        wait_screen(True, 5)

    check("Emergency opens the dialer over the lock screen", open_emergency())
    time.sleep(1.5)
    since = now()
    emu("tap", *INFO_BUTTON)
    check("its information button shows the emergency information",
          wait_log_phone(since, "emergency information shown"))
    check("still locked", wait_state(2, locked=True)[0])
    time.sleep(1)
    shot("emergency-1-information-over-lock")
    emu("key", "esc")
    check("Back closes it", wait_log_phone(since, "emergency information hidden"))
    emu("key", "esc")
    wait_log("wild.shell.buttons", "over-lock app=none", since, 6)

    # Not allowed on the lock screen: no button, so a tap there does nothing.
    emu("user", f"sed -i 's/^showOnLockScreen=.*/showOnLockScreen=false/' {CONF}")
    time.sleep(1)
    check("Emergency again", open_emergency())
    time.sleep(1.5)
    since = now()
    emu("tap", *INFO_BUTTON)
    time.sleep(1.5)
    check("with it turned off the information stays hidden", "shown" not in phone_log(since), phone_log(since))
    shot("emergency-2-information-off")
    emu("key", "esc")
    wait_log("wild.shell.buttons", "over-lock app=none", since, 6)
    emu("user", f"rm -f {CONF}", check=False)
    return finish("emergency")


def wait_log_phone(since, text, timeout=5):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if text in phone_log(since):
            return True
        time.sleep(0.4)
    return False


if __name__ == "__main__":
    sys.exit(main())
