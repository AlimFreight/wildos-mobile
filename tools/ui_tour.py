#!/usr/bin/env python3
"""Drive wild-shell in QEMU and screenshot each screen.

Boots the image, waits for the session, then uses QEMU's virtio tablet and
keyboard like a finger and a keyboard: swipes, taps and typing. Saves one
PNG per screen in OUT so they can be put side by side with the design.

Usage: ui_tour.py --image IMG --out DIR --pin PIN
"""

import argparse
import os
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boot_check as bc  # noqa: E402

W, H = 720, 1560  # the virtual screen in pixels; set from --screen


class Finger:
    """Positions are fractions of the screen (0..1), so the tour works at
    any screen size."""

    def __init__(self, qmp):
        self.qmp = qmp

    def _abs(self, x, y):
        return [{"type": "abs", "data": {"axis": "x", "value": int(x * 32767)}},
                {"type": "abs", "data": {"axis": "y", "value": int(y * 32767)}}]

    def _btn(self, down):
        self.qmp.cmd("input-send-event",
                     events=[{"type": "btn", "data": {"down": down, "button": "left"}}])

    def tap(self, x, y, hold=0.08):
        self.qmp.cmd("input-send-event", events=self._abs(x, y))
        self._btn(True)
        time.sleep(hold)
        self._btn(False)

    def swipe(self, x0, y0, x1, y1, seconds=0.35, hold_end=0.0):
        steps = 12
        self.qmp.cmd("input-send-event", events=self._abs(x0, y0))
        self._btn(True)
        for i in range(1, steps + 1):
            t = i / steps
            self.qmp.cmd("input-send-event", events=self._abs(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t))
            time.sleep(seconds / steps)
        time.sleep(hold_end)
        self._btn(False)

    def type(self, text):
        for ch in text:
            self.qmp.cmd("send-key", keys=[{"type": "qcode", "data": ch}])
            time.sleep(0.25)


def shot(qmp, out, name):
    # Nudge the pointer so a static screen still produces a fresh frame.
    path = os.path.join(out, f"{name}.png")
    r = qmp.cmd("screendump", filename=path, format="png", timeout=20)
    print(f"{name}: {'ok' if 'return' in r else r['error']['desc']}", flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--pin", default="123456")
    ap.add_argument("--boot-timeout", type=int, default=900)
    ap.add_argument("--arch", default="arm64")
    ap.add_argument("--screen", default="720x1560")
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)

    tmp = tempfile.mkdtemp()
    sp, qp = os.path.join(tmp, "serial"), os.path.join(tmp, "qmp")
    here = os.path.dirname(os.path.abspath(__file__))
    qemu = subprocess.Popen([os.path.join(here, "run-qemu.sh"), "--image", args.image, "--headless",
                             "--dev-pin", args.pin, "--arch", args.arch, "--screen", args.screen,
                             "--serial", f"unix:{sp},server=on,wait=off",
                             "--qmp", qp])
    try:
        bc.wait_for_socket(sp, qemu)
        bc.wait_for_socket(qp, qemu)
        serial = bc.Serial(sp, open(os.path.join(args.out, "serial.log"), "w"))
        qmp = bc.Qmp(qp)
        finger = Finger(qmp)

        bc.wait_for_login(serial, qmp, bc.Recorder("", 0), args.boot_timeout)
        print("system up; giving the session time to start", flush=True)
        time.sleep(90 if args.arch == "arm64" else 20)

        shot(qmp, args.out, "01-lock")
        finger.swipe(0.5, 0.85, 0.5, 0.4)
        time.sleep(3)
        shot(qmp, args.out, "02-pin")
        finger.type(args.pin)
        time.sleep(15)
        shot(qmp, args.out, "03-home")

        finger.swipe(0.2, 0.005, 0.2, 0.6, seconds=0.6)
        time.sleep(4)
        shot(qmp, args.out, "04-notifications")
        finger.swipe(0.5, 0.9, 0.5, 0.35)
        time.sleep(3)

        finger.swipe(0.8, 0.005, 0.8, 0.6, seconds=0.6)
        time.sleep(4)
        shot(qmp, args.out, "05-controls")
        finger.swipe(0.5, 0.9, 0.5, 0.35)
        time.sleep(3)

        finger.swipe(0.5, 0.75, 0.5, 0.35)
        time.sleep(4)
        shot(qmp, args.out, "06-all-apps")
        finger.tap(0.14, 0.25)  # first app in the grid
        time.sleep(1)
        shot(qmp, args.out, "07-app-opening")
        time.sleep(20)
        shot(qmp, args.out, "08-app")

        finger.swipe(0.5, 0.995, 0.5, 0.85, seconds=0.4, hold_end=0.8)
        time.sleep(4)
        shot(qmp, args.out, "09-recents")
        finger.tap(0.5, 0.995)
        time.sleep(4)
        shot(qmp, args.out, "10-home-again")
    finally:
        qemu.kill()


if __name__ == "__main__":
    main()
