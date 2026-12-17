#!/usr/bin/env python3
"""Presses KEY_WAKEUP once, as a phone's touch driver does for a tap with
the panel off (Tap to wake), for tests/emu/lock-power.py.

QEMU's keyboards cannot send that key, so this makes a uinput keyboard
with only KEY_WAKEUP, lets the compositor find it, presses the key and
removes the device again. Run as root in the guest.
"""

import fcntl
import os
import struct
import sys
import time

UI_SET_EVBIT = 0x40045564
UI_SET_KEYBIT = 0x40045565
UI_DEV_CREATE = 0x5501
UI_DEV_DESTROY = 0x5502
EV_SYN, EV_KEY = 0, 1
KEY_WAKEUP = 143


def event(fd, kind, code, value):
    now = time.time()
    os.write(fd, struct.pack("llHHi", int(now), int(now % 1 * 1e6), kind, code, value))


def main():
    settle = float(sys.argv[1]) if len(sys.argv) > 1 else 1.5
    fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
    fcntl.ioctl(fd, UI_SET_EVBIT, EV_KEY)
    fcntl.ioctl(fd, UI_SET_KEYBIT, KEY_WAKEUP)
    # struct uinput_user_dev: name, input_id, ff_effects_max, then four
    # arrays of 64 axis values, unused for a key.
    dev = struct.pack("80sHHHHi", b"wildos-test tap to wake", 0x06, 0x1234, 0x5678, 1, 0) + bytes(4 * 64 * 4)
    os.write(fd, dev)
    fcntl.ioctl(fd, UI_DEV_CREATE)
    time.sleep(settle)
    event(fd, EV_KEY, KEY_WAKEUP, 1)
    event(fd, EV_SYN, 0, 0)
    event(fd, EV_KEY, KEY_WAKEUP, 0)
    event(fd, EV_SYN, 0, 0)
    time.sleep(0.3)
    fcntl.ioctl(fd, UI_DEV_DESTROY)
    os.close(fd)


if __name__ == "__main__":
    main()
