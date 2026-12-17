#!/usr/bin/env python3
"""An app that closes itself hands the screen back to home.

Finishing the first-run welcome closed its window and left the shell with
no window and home hidden: a black screen until the phone was locked.
"""

import sys
import time

from emulib import expect, emu, finish, lock, unlock, wait_state


def main():
    lock()
    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("app-exit")

    emu("user", "setsid wild-settings --welcome >/dev/null 2>&1 < /dev/null &")
    ok, _ = wait_state(10, home=False, app="org.wildos.Settings")
    expect("the welcome comes forward over home", home=False, app="org.wildos.Settings")

    emu("user", "pkill -f 'wild-settings --welcome'")
    time.sleep(1.5)
    expect("home comes back when it closes", timeout=5, home=True, windows="0")
    return finish("app-exit")


if __name__ == "__main__":
    sys.exit(main())
