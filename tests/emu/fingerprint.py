#!/usr/bin/env python3
"""Fingerprint in the shell and Settings, against a stand-in for fprintd and
the bridge (tests/emu/fingerprint/fake_fprintd.py), as the emulator has no
sensor.

Without a device there is no fingerprint UI at all. With the stand-in and a
finger enrolled: refused after a restart until the PIN; then offered on the
lock screen, with the sensor's mark where the Pixel 6's sensor is, a touch
there opening nothing, a finger that does not match counted, five of them
turning it off until the PIN, Lockdown turning it off, and a match
unlocking. On home, a hold on the sensor while a capture is armed starts
no edit mode. Settings shows Fingerprint, asks for the PIN, adds a finger
touch by touch, renames and deletes it.

The stand-in stays running afterwards; restart the emulator to be rid of it.
"""

import json
import time

from emulib import H, PIN, W, check, emu, expect, finish, lock, shot, state, wait_state

DEVICE = "/net/reactivated/Fprint/Device/0"
# The Pixel 6's sensor (540, 1769, r 113 on 1080 wide), on this screen.
SX, SY = 540 * W / 1080, 1769 * W / 1080


def fake(method, *args):
    a = " ".join(args)
    return emu("sh", "gdbus call --system --dest net.reactivated.Fprint "
                     f"--object-path {DEVICE} --method org.wildos.FakeFprint.{method} {a}", check=False)


def fake_status():
    out = fake("Status")
    try:
        return json.loads(eval(out)[0])
    except Exception:
        return {}


def start_fake():
    emu("sh", "rm -rf /usr/local/lib/fake-fp")
    emu("push", "tests/emu/fingerprint", "/usr/local/lib/fake-fp")
    emu("sh", "cp /usr/local/lib/fake-fp/fingerprint/fake-fprintd.conf /etc/dbus-1/system.d/; "
              "dbus-send --system --type=method_call --dest=org.freedesktop.DBus / "
              "org.freedesktop.DBus.ReloadConfig; systemctl stop fake-fprintd 2>/dev/null; "
              "systemctl reset-failed fake-fprintd 2>/dev/null; rm -f /run/fake-fprintd.json; "
              "systemd-run --unit fake-fprintd python3 /usr/local/lib/fake-fp/fingerprint/fake_fprintd.py")
    time.sleep(2)


def wake():
    emu("user", "gdbus call --session --dest org.gnome.ScreenSaver --object-path "
                "/org/gnome/ScreenSaver --method org.gnome.ScreenSaver.SimulateUserActivity", check=False)
    time.sleep(1)


def settings(page):
    wake()
    emu("user", "pkill -x wild-settings; setsid env XDG_CURRENT_DESKTOP=Wild:Phosh:GNOME "
                "QT_WAYLAND_DISABLE_WINDOWDECORATION=1 QT_QPA_PLATFORM=wayland "
                f"wild-settings --page {page} > /tmp/wild-settings-fp.log 2>&1 < /dev/null &", check=False)
    wait_state(10, home=False, app="org.wildos.Settings")
    time.sleep(3)


def hold(x, y):
    emu("swipe", x, y, x, y, "--ms", 900)
    time.sleep(0.6)


def pin_unlock():
    """emulib's unlock, with the swipe starting above the sensor: one that
    starts on it while a finger is awaited moves nothing."""
    emu("swipe", W / 2, H * 0.55, W / 2, H * 0.2, "--ms", 300)
    time.sleep(1.2)
    emu("type", PIN)
    return wait_state(8, locked=False)[0]


def stop_fake():
    emu("sh", "systemctl stop fake-fprintd 2>/dev/null; systemctl reset-failed fake-fprintd 2>/dev/null; "
              "rm -rf /run/wildos-fp-ui /run/fake-fprintd.json", check=False)


def unlocked_this_boot():
    n = emu("sh", "journalctl -b --no-pager -o cat SYSLOG_IDENTIFIER=wild-shell "
                  "| grep wild.shell.state | grep -c locked=false", check=False)
    return n.splitlines()[-1].strip() not in ("", "0") if n else False


def main():
    # Right after a start (nothing unlocked yet this boot): a finger is
    # refused until the PIN, even with one enrolled.
    if not unlocked_this_boot():
        start_fake()
        fake("SetEnrolled", "wild", "\"['right-index-finger']\"")
        wake()
        time.sleep(1)
        expect("after a restart the finger is refused until the PIN", locked=True, fp="off")
        shot("fp-after-restart")
    else:
        print("note: not a fresh start, so the after-a-restart rule is not checked")

    # No device: nothing of fingerprint anywhere.
    stop_fake()
    lock()
    wake()
    expect("no device: the lock screen offers no finger", fp="off")
    shot("fp-none-lock")
    if not pin_unlock():
        check("unlocks with the PIN", False)
        return finish("fingerprint")
    settings("privacy")
    shot("fp-none-privacy")
    settings("fingerprint")
    shot("fp-none-page")
    emu("user", "pkill -x wild-settings", check=False)

    start_fake()
    fake("SetEnrolled", "wild", "\"['right-index-finger']\"")

    lock()
    if not pin_unlock():
        check("unlocks with the PIN", False)
        return finish("fingerprint")
    lock()
    wake()
    expect("after the PIN, the lock screen listens for a finger", fp="on")
    shot("fp-lock")

    # The sensor is not a tap on the lock face.
    emu("tap", SX, SY)
    time.sleep(0.8)
    expect("a tap on the sensor does not open the PIN pad", stage="lock")
    hold(SX + 10, SY + 10)
    expect("a hold on the sensor does nothing either", stage="lock")

    emu("swipe", W / 2, H * 0.62, W / 2, H * 0.25, "--ms", 300)
    time.sleep(1.2)
    expect("the PIN pad comes up", stage="pin")
    shot("fp-pin-pad")
    emu("tap", SX, SY)
    time.sleep(0.5)
    expect("a tap on the sensor types no digit", pin="0")

    fake("Touch", "nomatch")
    time.sleep(0.3)
    shot("fp-pin-nomatch")
    expect("a finger that does not match is counted", fpFails="1", fp="on")

    for i in range(4):
        fake("Touch", "nomatch")
        time.sleep(0.6)
    expect("after 5 fingers that do not match, only the PIN", fpFails="5", fp="off")
    emu("type", PIN)
    expect("the PIN unlocks and clears the count", locked=False, fpFails="0")

    lock()
    wake()
    expect("listening again after the PIN", fp="on")
    fake("Touch", "match")
    expect("a finger that matches unlocks", locked=False)
    time.sleep(1)
    check("the shell lets go of the sensor after unlocking", not fake_status().get("claimed"))

    # Lockdown from the power menu.
    emu("key", "power:800")
    time.sleep(1.5)
    emu("tap", W * 0.30, H * 0.57)
    time.sleep(1.5)
    wake()
    expect("Lockdown locks with the finger refused", locked=True, fp="off")
    emu("key", "power")
    time.sleep(1)
    emu("key", "power")
    time.sleep(1)
    if not pin_unlock():
        check("unlocks with the PIN after Lockdown", False)
        return finish("fingerprint")

    # Home: a hold on the sensor while it is armed starts no edit mode.
    expect("home", locked=False, home=True)
    fake("Arm", "enroll")
    time.sleep(0.5)
    hold(SX, SY)
    expect("while a capture is armed, a hold on the sensor starts nothing", edit="false", menu="none")
    fake("Arm", "idle")
    time.sleep(1)
    hold(SX, SY)
    expect("with nothing armed the same hold starts edit mode", edit="true")
    emu("tap", W - 62, 86)
    expect("Done", edit="false")

    # Settings: the row, the PIN first, then the list.
    emu("user", "rm -f /home/wild/.config/wildos/fingerprints.conf", check=False)
    settings("privacy")
    shot("fp-privacy")
    settings("fingerprint")
    shot("fp-settings-pin")
    emu("tap", W / 2, 700)
    emu("type", PIN)
    emu("key", "ret")
    time.sleep(2.5)
    shot("fp-settings-list")

    # Add a fingerprint, touch by touch.
    emu("tap", 170, 263)
    time.sleep(1.5)
    shot("fp-setup-intro")
    emu("tap", W / 2, 791)
    time.sleep(1.5)
    check("Continue starts an enrollment", fake_status().get("action") == "enroll", str(fake_status()))
    shot("fp-setup-start")
    for i in range(5):
        fake("Touch", "pass")
        time.sleep(0.4)
    time.sleep(0.8)
    shot("fp-setup-progress")
    fake("Touch", "short")
    time.sleep(0.4)
    shot("fp-setup-short")
    for i in range(4):
        fake("Touch", "pass")
        time.sleep(0.4)
    time.sleep(0.8)
    shot("fp-setup-edges")
    for i in range(3):
        fake("Touch", "pass")
        time.sleep(0.4)
    time.sleep(1.5)
    shot("fp-setup-done")
    enrolled = fake_status().get("enrolled", {}).get("wild", [])
    check("the finger is enrolled", len(enrolled) == 2, str(enrolled))
    emu("tap", W / 2, 861)
    time.sleep(1.5)
    shot("fp-settings-two")

    # Delete the new one.
    emu("tap", 382, 266)
    time.sleep(1.2)
    shot("fp-settings-options")
    emu("tap", W / 2, 814)
    time.sleep(1.2)
    emu("tap", W / 2, 796)
    time.sleep(2)
    enrolled = fake_status().get("enrolled", {}).get("wild", [])
    check("Delete removes it", enrolled == ["right-index-finger"], str(enrolled))
    shot("fp-settings-deleted")

    # Unlock the phone off: the lock screen stops listening.
    emu("tap", 375, 384)
    time.sleep(1)
    emu("user", "pkill -x wild-settings", check=False)
    lock()
    wake()
    expect("with Unlock the phone off, no finger on the lock screen", fp="off")
    emu("user", "sed -i '/^unlock=/d' /home/wild/.config/wildos/shell.conf", check=False)
    pin_unlock()

    return finish("fingerprint")


if __name__ == "__main__":
    raise SystemExit(main())
