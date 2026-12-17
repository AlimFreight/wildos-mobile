#!/usr/bin/env python3
"""Screen timeout, the power key and suspend.

With no touch for the timeout the screen dims, goes off and the phone locks;
the lock screen goes dark sooner (10 s). The power key turns the screen off
and on, always back to the lock screen. With the screen off the phone
suspends after 10 s unless something keeps it awake; the emulator has no
battery, which counts as the charger, so the test lets it sleep on external
power for the last part. The emulator's power key is the VM's ACPI power
button, a wakeup source as a phone's power key is.
"""

import os
import re
import sys
import time

from emulib import check, emu, finish, lock, screen_stays_on, shot, unlock, wait_state

SHELL_CONF = "/home/wild/.config/wildos/shell.conf"


def power_log():
    """The shell's power lines this boot, as (seconds, message)."""
    out = emu("sh", "journalctl -b --no-pager -o short-monotonic _COMM=wild-shell "
                    "| grep 'wild.shell.power' | tail -n 40", check=False)
    lines = []
    for line in out.splitlines():
        m = re.match(r"\[\s*([0-9.]+)\].*wild\.shell\.power: (.*)$", line)
        if m:
            lines.append((float(m.group(1)), m.group(2).strip()))
    return lines


def screen_on():
    """The shell's last word on the screen, or None if it has said nothing."""
    states = [msg for _, msg in power_log() if msg in ("screen on", "screen off")]
    return states[-1] == "screen on" if states else None


def output_enabled():
    out = emu("sh", "cat /sys/class/drm/card*-*/enabled | head -n 1", check=False)
    return out.strip().splitlines()[-1] == "enabled" if out.strip() else False


def wait_screen(on, timeout):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if screen_on() == on:
            return True
        time.sleep(0.5)
    return False


def displaying(path):
    """A screenshot with something on it: QEMU's "Display output is not
    active" screen is a few hundred bytes as a PNG."""
    return os.path.getsize(path) > 20000


def uptime():
    return float(emu("sh", "cut -d' ' -f1 /proc/uptime").splitlines()[-1])


def main():
    lock()
    emu("user", "gsettings set org.gnome.desktop.session idle-delay 30")
    if screen_on() is False:
        emu("key", "power")
        wait_screen(True, 5)

    # Unlocked: dim at 25 s (5 s before the timeout), off at 30 s, locked
    # once the 5 s grace period is over.
    check("unlocks", unlock())
    start = uptime()
    off = wait_screen(False, 45)
    check("the screen goes off by itself", off)
    log = [(t, m) for t, m in power_log() if t >= start]
    dim = next((t for t, m in log if m == "idle, dimming"), None)
    gone = next((t for t, m in log if m == "screen off"), None)
    check("it dims about 25 s after the last touch", dim is not None and 22 <= dim - start <= 28,
          f"dimmed at {dim and dim - start:.1f} s" if dim else "never dimmed")
    check("it goes off about 30 s after the last touch", gone is not None and 27 <= gone - start <= 33,
          f"off at {gone and gone - start:.1f} s" if gone else "never went off")
    check("the display is off", not output_enabled())
    check("the phone locks after the grace period", wait_state(9, locked=True)[0])
    check("wildos-perfd is told the screen is off",
          "screen=off" in emu("sh", "cat /run/user/1000/wildos/perf-state", check=False))
    shot("power-1-screen-off")

    # The power key: on, to the lock screen.
    emu("key", "power")
    check("the power key turns the screen on", wait_screen(True, 5))
    time.sleep(1.5)
    check("the display is on", output_enabled())
    check("it shows the lock screen", wait_state(3, locked=True, home=True)[0])
    check("the lock screen is on show", displaying(shot("power-2-woken-to-lock-screen")))

    # The lock screen alone goes dark 10 s after it lit up.
    start = [t for t, m in power_log() if m == "screen on"][-1]
    check("the lock screen goes dark by itself", wait_screen(False, 20))
    gone = next((t for t, m in power_log() if t >= start and m == "screen off"), None)
    check("after about 10 s", gone is not None and 7 <= gone - start <= 13,
          f"off at {gone and gone - start:.1f} s" if gone else "never went off")

    # Off and on again with the key, quickly, as a person who changes their
    # mind: the screen must come back.
    emu("key", "power")
    wait_screen(True, 5)
    # Apart by more than the 300 ms in which a second press opens the
    # camera (tests/emu/buttons.py).
    emu("key", "power")
    time.sleep(0.6)
    emu("key", "power")
    time.sleep(2)
    check("a quick off and on leaves the screen on", screen_on() is True and output_enabled())
    check("and showing", displaying(shot("power-quick-toggle")))
    emu("key", "power")
    check("the power key turns the screen off", wait_screen(False, 5))

    # Suspend: allowed on external power for this part, 10 s after the
    # screen goes off.
    before = int(emu("sh", "cat /sys/power/suspend_stats/success").splitlines()[-1])
    emu("user", f"printf '[power]\\nsuspendOnCharger=true\\n' >> {SHELL_CONF}")
    # Asleep from here: the console does not answer until something wakes
    # the guest.
    time.sleep(16)
    emu("key", "power")
    check("the power key wakes it to the screen", wait_screen(True, 10))
    after = int(emu("sh", "cat /sys/power/suspend_stats/success").splitlines()[-1])
    check("it was asleep", after > before, f"suspend count {before} -> {after}")
    check("the shell saw the resume", any(m.startswith("resumed") for _, m in power_log()))
    check("the display is on after the resume", output_enabled())
    check("still locked", wait_state(3, locked=True)[0])
    emu("user", f"sed -i '/^\\[power\\]/,/^suspendOnCharger/d' {SHELL_CONF}")
    # QEMU's virtual GPU loses the compositor's buffers in a suspend (the
    # phones' GPUs do not), so the picture only comes back with a new
    # session: restart the guest for whatever runs next.
    shot("power-3-after-suspend")
    # Back to the image's own timeout (emulator images never blank by themselves).
    emu("user", "gsettings reset org.gnome.desktop.session idle-delay")
    print("NOTE the VM's picture does not survive a suspend; rebooting the guest")
    emu("reboot")
    time.sleep(5)
    emu("wait", "--timeout", "300")
    lock()
    return finish("power")


if __name__ == "__main__":
    sys.exit(main())
