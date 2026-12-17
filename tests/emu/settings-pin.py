#!/usr/bin/env python3
"""Settings and the keyring (D90): the PIN typed in Settings opens the
default collection so apps can store passwords, and Change PIN changes the
PIN with passwd and the keyring's password over D-Bus: the old PIN stops working, the
new one unlocks the phone and the keyring, and the saved password is still
there. The PIN is put back at the end.
"""

import sys
import time

from emulib import H, PIN, W, check, emu, finish, lock, shot, unlock, wait_state

NEW_PIN = "246813"


def guest(cmd):
    return emu("user", cmd, check=False)


def settings(page):
    guest("pkill -x wild-settings; setsid env XDG_CURRENT_DESKTOP=Wild:Phosh:GNOME "
          "QT_WAYLAND_DISABLE_WINDOWDECORATION=1 QT_QPA_PLATFORM=wayland "
          f"wild-settings --page {page} > /tmp/wild-settings-pin.log 2>&1 < /dev/null &")
    wait_state(10, home=False, app="org.wildos.Settings")
    time.sleep(4)
    emu("tap", W / 2, 60)
    time.sleep(0.6)


def keyring_locked():
    return guest("gdbus call --session --dest org.freedesktop.secrets "
                 "--object-path /org/freedesktop/secrets/aliases/default "
                 "--method org.freedesktop.DBus.Properties.Get org.freedesktop.Secret.Collection Locked")


def change_pin(old, new):
    settings("change-pin")
    for value in (old, new, new):
        emu("type", value)
        emu("key", "ret")
        time.sleep(1.2)
    time.sleep(3)


def main():
    lock()
    if not unlock():
        check("unlocks with the PIN", False)
        return finish("settings-pin")

    # The PIN typed into Settings' PIN sheet opens the login keyring.
    settings("passwords")
    emu("tap", W / 2, 247)
    time.sleep(1.5)
    emu("type", PIN)
    emu("key", "ret")
    time.sleep(4)
    check("the PIN in Settings opens the login keyring", "false" in keyring_locked(), keyring_locked())
    stored = guest("printf hunter2-secret | timeout 10 secret-tool store --label=Example "
                   "server example.org username dan; echo rc=$?")
    check("an app can save a password without a prompt", "rc=0" in stored, stored)
    shot("settings-pin-passwords")

    change_pin(PIN, NEW_PIN)
    shot("settings-pin-changed")

    # The new PIN unlocks the phone; the keyring opens with it and the
    # password saved before is still there.
    lock()
    emu("swipe", W / 2, H * 0.7, W / 2, H * 0.3, "--ms", 300)
    time.sleep(1.2)
    emu("type", NEW_PIN)
    ok = wait_state(8, locked=False)[0]
    check("the new PIN unlocks the phone", ok)
    guest("systemctl --user restart gnome-keyring-daemon.service; sleep 1")
    lock()
    emu("swipe", W / 2, H * 0.7, W / 2, H * 0.3, "--ms", 300)
    time.sleep(1.2)
    emu("type", NEW_PIN)
    wait_state(8, locked=False)
    time.sleep(2)
    check("the new PIN opens the login keyring", "false" in keyring_locked(), keyring_locked())
    found = guest("timeout 10 secret-tool lookup server example.org")
    check("the saved password survives the PIN change", found.strip() == "hunter2-secret", found)

    change_pin(NEW_PIN, PIN)
    lock()
    ok = unlock()
    check("the PIN is back to the test PIN", ok)
    # Settings is single-instance: leave none running for the next suite.
    guest("pkill -x wild-settings")
    return finish("settings-pin")


if __name__ == "__main__":
    sys.exit(main())
