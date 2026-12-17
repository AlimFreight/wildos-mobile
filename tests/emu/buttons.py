#!/usr/bin/env python3
"""The hardware buttons beyond on and off (docs/gestures.md, Buttons).

Hold power for the power menu; Emergency from it opens the emergency
dialer over the lock screen. Press power twice for the camera: over the
lock screen when locked (wild-camera --secure, the lock coming back when it
goes), the ordinary camera when not. Power and volume down take a
screenshot into ~/Pictures/Screenshots, with no metadata, and leave the
volume alone; Delete on its thumbnail removes it.

The ACPI power button only taps, so holds and chords use the keyboard's
power key (tools/emu.py: power:MS, power+volumedown:MS).
"""

import re
import sys
import time

from emulib import H, W, check, emu, finish, lock, shot, unlock, wait_state
from power import screen_on, wait_screen

S = W / 390
SHOTS = "/home/wild/Pictures/Screenshots"


def log(category, since):
    return emu("sh", f"journalctl -b --no-pager -o cat --since @{since} SYSLOG_IDENTIFIER=wild-shell "
                     f"| grep '{category}'", check=False)


def now():
    return emu("sh", "date +%s.%N").splitlines()[-1].strip()


def wait_log(category, text, since, timeout=6):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if text in log(category, since):
            return True
        time.sleep(0.4)
    return False


def running(pattern):
    # Anchored, or it finds the shell running pgrep.
    return emu("sh", f"pgrep -f '^[^ ]*{pattern}' >/dev/null && echo yes || echo no").splitlines()[-1] == "yes"


def screenshots():
    out = emu("user", f"ls -1 {SHOTS} 2>/dev/null || true", check=False)
    return [l for l in out.splitlines() if l.endswith(".png")]


def volume():
    out = emu("user", "wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null || true", check=False)
    m = re.search(r"Volume: ([0-9.]+)", out)
    return float(m.group(1)) if m else None


def png_chunks(path):
    return emu("sh", "python3 -c \"import struct,sys;d=open(sys.argv[1],'rb').read();i=8;o=[]\n"
                     "while i<len(d):\n n,t=struct.unpack('>I4s',d[i:i+8]);o.append(t.decode());i+=12+n\n"
                     f"print(' '.join(sorted(set(o))))\" '{path}'").splitlines()[-1]


def main():
    lock()
    # A power menu left open by a person at the window.
    emu("key", "esc")
    if screen_on() is False:
        emu("key", "power")
        wait_screen(True, 5)

    # Hold power: the menu, over the lock screen.
    since = now()
    emu("key", "power:900")
    check("holding power opens the power menu", wait_log("wild.shell.buttons", "power-menu=true", since))
    time.sleep(0.6)
    shot("buttons-1-power-menu")
    check("the screen stays on", screen_on() is True)
    emu("tap", W * 0.2, H * 0.85)
    check("a tap outside closes it", wait_log("wild.shell.buttons", "power-menu=false", since))

    # Emergency, over the lock screen.
    time.sleep(0.8)
    since = now()
    emu("key", "power:900")
    wait_log("wild.shell.buttons", "power-menu=true", since)
    time.sleep(0.6)
    # Emergency is the grid's bottom-right tile (PowerMenu.qml: the card 36pt
    # in at 34% of the height, 116pt tiles 10pt apart inside 12pt), and its
    # sheet's red button calls (at 36% of the height, 72pt tall).
    tile_w = (W - 72 * S - 24 * S - 10 * S) / 2
    emu("tap", 36 * S + 12 * S + tile_w * 1.5 + 10 * S, round(H * 0.34) + (12 + 116 + 10 + 58) * S)
    time.sleep(0.8)
    emu("tap", W / 2, round(H * 0.36) + 36 * S)
    over = wait_log("wild.shell.buttons", "over-lock app=org.wildos.Phone", since, 10)
    check("Emergency opens the emergency dialer over the lock screen", over)
    time.sleep(1.5)
    shot("buttons-2-emergency")
    check("the phone is still locked", wait_state(2, locked=True)[0])
    emu("key", "esc")
    check("Back leaves it, back to the lock screen",
          wait_log("wild.shell.buttons", "over-lock app=none", since, 6))
    time.sleep(1)
    shot("buttons-3-back-to-lock")

    # Twice, locked: the secure camera over the lock screen.
    since = now()
    emu("key", "power", "power")
    check("two presses open the camera over the lock screen",
          wait_log("wild.shell.buttons", "over-lock app=org.wildos.Camera.Secure", since, 10))
    check("the screen is on", wait_screen(True, 3))
    check("it is the secure camera", running("wild-camera --secure"))
    time.sleep(1.5)
    shot("buttons-4-secure-camera")
    check("still locked", wait_state(2, locked=True)[0])
    emu("tap", W / 2, H - 6)
    check("the bar at the bottom returns to the lock screen",
          wait_log("wild.shell.buttons", "over-lock app=none", since, 6))
    end = time.monotonic() + 5
    while running("wild-camera --secure") and time.monotonic() < end:
        time.sleep(0.4)
    check("and the secure camera has quit", not running("wild-camera --secure"))
    shot("buttons-5-lock-after-camera")

    # Twice, unlocked: the ordinary camera.
    check("unlocks", unlock())
    time.sleep(1)
    emu("key", "power", "power")
    ok, s = wait_state(10, locked=False, app="org.wildos.Camera")
    check("unlocked, two presses open the camera", ok, f"shell says {s}")
    time.sleep(1.5)
    shot("buttons-6-camera-unlocked")
    emu("user", "pkill -f '^/usr/bin/wild-camera' || true", check=False)
    time.sleep(1.5)

    # Power and volume down: a screenshot, and no volume step.
    before = screenshots()
    vol = volume()
    since = now()
    emu("key", "power+volumedown:120")
    time.sleep(0.25)
    shot("buttons-7-screenshot-flash")
    check("power and volume down take a screenshot",
          wait_log("wild.shell.screenshot", "saved", since, 6))
    # The thumbnail stays 6 s: picture and Delete first, the checks after.
    time.sleep(0.8)
    shot("buttons-8-screenshot-thumbnail")
    added = [f for f in screenshots() if f not in before]
    check("into ~/Pictures/Screenshots", len(added) == 1, f"new files {added}")
    if added:
        chunks = png_chunks(f"{SHOTS}/{added[0]}")
        check("with no metadata", chunks == "IDAT IEND IHDR", chunks)
    # Delete, the last of the buttons beside the picture.
    bottom = H - 44 * S
    emu("tap", (16 + 92 + 10 + 40) * S, bottom - 22 * S)
    time.sleep(1)
    check("Delete removes it", all(f not in screenshots() for f in added))
    m = re.search(r"captured (\d+)x(\d+) in (\d+) ms", log("wild.shell.screenshot", since))
    if m:
        print(f"MEASURE screenshot {m.group(1)}x{m.group(2)} captured in {m.group(3)} ms")
    check("the volume did not change", volume() == vol, f"{vol} then {volume()}")
    check("and the volume panel stayed away", wait_state(1, hud=False)[0])

    # Volume down alone still brings the volume panel, a moment later.
    emu("key", "volumedown")
    ok, _ = wait_state(2, hud=True)
    check("volume down alone still shows the volume panel", ok)
    return finish("buttons")


if __name__ == "__main__":
    sys.exit(main())
