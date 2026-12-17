#!/usr/bin/env python3
"""A call while the phone is locked shows over the lock screen.

wild-phone's demo call (--demo with WILD_APP_STATE=incoming) rings with no
modem. Its window, titled "Call", comes up over the lock screen; Accept,
End call and Decline work without unlocking; when the call is over the
lock screen comes back, and the rest of Phone (the dialer, titled "Phone")
never shows while locked.
"""

import sys
import time

from emulib import H, W, check, emu, finish, lock, shot, wait_state
from buttons import now, wait_log
from power import screen_on, wait_screen

S = W / 390
# Decline and Accept (or End call across both) sit 29pt above the bottom,
# 64pt tall, 16pt in from the sides.
BUTTON_Y = H - (29 + 32) * S


def ring():
    emu("user", "pkill -f '^wild-phone --demo' || true; "
                "WILD_APP_STATE=incoming setsid wild-phone --demo >/dev/null 2>&1 < /dev/null &", check=False)


def main():
    lock()
    emu("key", "esc")
    if screen_on() is False:
        emu("key", "power")
        wait_screen(True, 5)

    # Ring, answer, hang up.
    since = now()
    ring()
    check("an incoming call shows over the lock screen",
          wait_log("wild.shell.buttons", "over-lock call title=Call", since, 15))
    check("the phone stays locked", wait_state(2, locked=True)[0])
    time.sleep(1.5)
    shot("calls-1-incoming-over-lock")
    emu("tap", W * 0.75, BUTTON_Y)
    time.sleep(1.5)
    check("Accept answers without unlocking", "over-lock app=none" not in
          emu("sh", f"journalctl -b --no-pager -o cat --since @{since} | grep wild.shell.buttons", check=False))
    check("still locked during the call", wait_state(2, locked=True)[0])
    shot("calls-2-in-call-over-lock")
    emu("tap", W / 2, BUTTON_Y)
    check("when the call ends the lock screen returns",
          wait_log("wild.shell.buttons", "over-lock app=none", since, 8))
    check("locked", wait_state(2, locked=True)[0])
    time.sleep(1)
    shot("calls-3-lock-after-call")
    # The demo's window stays open with its dialer; it must stay under the lock.
    time.sleep(1)
    out = emu("sh", f"journalctl -b --no-pager -o cat --since @{since} | grep wild.shell.buttons", check=False)
    check("the dialer does not come over the lock screen", out.strip().endswith("over-lock app=none"), out)

    # Ring again and decline.
    since = now()
    ring()
    check("a second call shows over the lock screen",
          wait_log("wild.shell.buttons", "over-lock call title=Call", since, 15))
    time.sleep(1.5)
    emu("tap", W * 0.25, BUTTON_Y)
    check("Decline ends it and the lock screen returns",
          wait_log("wild.shell.buttons", "over-lock app=none", since, 8))
    check("still locked", wait_state(2, locked=True)[0])

    emu("user", "pkill -f '^wild-phone --demo' || true", check=False)
    return finish("calls")


if __name__ == "__main__":
    sys.exit(main())
