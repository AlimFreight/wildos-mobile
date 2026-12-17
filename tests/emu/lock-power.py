#!/usr/bin/env python3
"""The test list of the lock, power and volume behaviour spec.

The ones the emulator can run: digits kept under the volume bar and the
power menu, cleared by the power key; the compact bar never types a digit;
the lockout wait kept across a restart of the shell; the volume keys with
the screen off; the dim and the touch that only wakes; the grace period;
the power menu at the 500 ms mark of a hold with H4; the power-off slide
let go early; Require PIN to power off; the power key closing the menu.
The 6T's alert slider, the 12 s forced restart, fingerprint and the frame
rate need the phone.
"""

import os
import re
import sys
import time

from emulib import H, HERE, PIN, W, check, emu, finish, lock, shot, state, unlock, wait_state
from buttons import now, wait_log
from power import power_log, screen_on, uptime, wait_screen

S = W / 390
SHELL_CONF = "/home/wild/.config/wildos/shell.conf"
LOCK_CONF = "/home/wild/.config/wildos/wild-shell.conf"

# The volume bar's column (VolumeHud.qml): 10pt in from the right, its top
# at 17.8% of the height, the 200pt bar then 8pt and the 48pt button.
BAR_X = W - (10 + 24) * S
BAR_TOP = round(H * 0.178)
CLOSE_Y = BAR_TOP + (200 + 8 + 24) * S
# Power menu (PowerMenu.qml): the card 36pt in, at 34% of the height, tiles
# in two columns 10pt apart inside 12pt of padding, 116pt tall.
CARD_X = 36 * S
CARD_Y = round(H * 0.34)
TILE_W = (W - 72 * S - 24 * S - 10 * S) / 2
OFF_TILE = (CARD_X + 12 * S + TILE_W / 2, CARD_Y + (12 + 58) * S)
RESTART_TILE = (CARD_X + 12 * S + TILE_W + 10 * S + TILE_W / 2, CARD_Y + (12 + 58) * S)
OUTSIDE = (W * 0.2, H * 0.85)
# The slide: 16pt in, at 39% of the height, a 60pt knob 6pt in.
SLIDE_Y = round(H * 0.39) + 36 * S
KNOB_X = (16 + 6 + 30) * S
TRAVEL = W - 32 * S - 60 * S - 12 * S


def pin_len():
    return int(state().get("pin", "-1"))


def wait_pin(n, timeout=4):
    return wait_state(timeout, pin=str(n))[0]


def open_pad():
    emu("swipe", W / 2, H * 0.7, W / 2, H * 0.3, "--ms", 300)
    return wait_state(4, stage="pin")[0]


def set_conf(key, value):
    section, name = key.split("/")
    # A second [power] group, as tests/emu/power.py does: QSettings merges it.
    emu("user", f"printf '[{section}]\\n{name}={value}\\n' >> {SHELL_CONF}")
    time.sleep(1.2)


def del_conf(key):
    section, name = key.split("/")
    emu("user", f"sed -i '/^{name}=/d' {SHELL_CONF} 2>/dev/null || true", check=False)
    time.sleep(1.2)


def wake():
    if screen_on() is False:
        emu("key", "power")
        wait_screen(True, 5)
        time.sleep(1)


def log_since(since, pattern):
    return emu("sh", f"journalctl -b --no-pager -o cat --since @{since} SYSLOG_IDENTIFIER=wild-shell "
                     f"| grep -E '{pattern}'", check=False)


def digits_under_overlays():
    lock()
    check("the PIN pad opens", open_pad())
    emu("type", "123")
    check("three digits typed", wait_pin(3), str(state()))

    # 1: the volume bar over the pad.
    emu("key", "volumeup")
    time.sleep(0.3)
    emu("key", "volumeup")
    check("volume up shows the compact bar", wait_state(3, hud="true")[0])
    time.sleep(0.6)
    shot("lp-1-compact-bar")
    check("the digits are still there under the bar", pin_len() == 3, str(state()))
    emu("tap", BAR_X, CLOSE_Y)
    check("the close button hides the bar", wait_state(4, hud="false")[0], str(state()))
    check("the digits are still there after closing it", pin_len() == 3, str(state()))
    emu("type", "4")
    check("the next key adds a fourth", wait_pin(4), str(state()))

    # 4: dragging the compact bar enters nothing.
    emu("key", "volumeup")
    wait_state(3, hud="true")
    time.sleep(0.5)
    emu("swipe", BAR_X, BAR_TOP + 150 * S, BAR_X, BAR_TOP + 40 * S, "--ms", 400)
    time.sleep(0.6)
    check("dragging the compact bar enters no digit", pin_len() == 4, str(state()))
    emu("tap", BAR_X, CLOSE_Y)
    wait_state(4, hud="false")

    # 2: the power menu over the pad.
    for _ in range(4):
        emu("key", "backspace")
    emu("type", "123")
    wait_pin(3)
    since = now()
    emu("key", "power:900")
    check("holding power opens the menu over the pad", wait_log("wild.shell.buttons", "power-menu=true", since))
    time.sleep(0.6)
    shot("lp-2-menu-over-pad")
    emu("tap", *OUTSIDE)
    check("a tap outside closes it", wait_log("wild.shell.buttons", "power-menu=false", since))
    time.sleep(0.6)
    check("the 3 digits are still there", pin_len() == 3 and state().get("stage") == "pin", str(state()))

    # 3: the power key clears them.
    emu("key", "power")
    check("power turns the screen off", wait_screen(False, 5))
    emu("key", "power")
    wait_screen(True, 5)
    time.sleep(1)
    s = state()
    check("on waking the pad is empty, on the lock screen", s.get("pin") == "0" and s.get("stage") == "lock", str(s))


def wrong_pins(n):
    for _ in range(n):
        emu("type", "000000")
        time.sleep(1.8)


def wait_out(timeout):
    """Until the lockout's wait is over (the trace says wait=0 once it ends)."""
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if state().get("wait") == "0":
            return True
        time.sleep(2)
    return False


def lockout():
    # 5: wrong PINs earn the table's wait, a restart during the wait keeps
    # it, and the right PIN afterwards resets the count. Ten wrong ones (a
    # minute's wait) so the wait outlasts the guest's restart.
    lock()
    check("starts from no wrong PINs", unlock())
    lock()
    open_pad()
    wrong_pins(5)
    s = state()
    check("five wrong PINs give a 30 s wait", 25 <= int(s.get("wait", "0")) <= 30, str(s))
    shot("lp-5-lockout")
    check("the wait runs out", wait_out(45))
    emu("key", "esc")
    time.sleep(0.5)
    if state().get("stage") != "pin":
        open_pad()
    wrong_pins(5)
    s = state()
    check("ten give a minute", 50 <= int(s.get("wait", "0")) <= 60, str(s))
    until = float(emu("user", f"sed -n 's/^waitUntil=//p' {LOCK_CONF}", check=False).splitlines()[-1] or 0)
    emu("reboot")
    time.sleep(5)
    emu("wait", "--timeout", "300")
    time.sleep(4)
    left = until / 1000 - float(now())
    s = state()
    if left > 3:
        check("the wait survives a restart", int(s.get("wait", "0")) > 0, f"{left:.0f} s left, shell says {s}")
        shot("lp-5-lockout-after-restart")
    else:
        print(f"NOTE the restart took longer than the wait ({left:.0f} s left)")
    failures = emu("user", f"grep -E '^failures=' {LOCK_CONF} || echo failures=0", check=False)
    check("the count survives a restart", failures.strip().endswith("=10"), failures)
    check("and the wait runs out", wait_out(70))
    emu("key", "esc")
    time.sleep(0.5)
    if state().get("stage") != "pin":
        open_pad()
    emu("type", PIN)
    check("the right PIN after the wait unlocks", wait_state(8, locked=False)[0], str(state()))
    time.sleep(1)
    failures = emu("user", f"grep -E '^failures=' {LOCK_CONF} || echo failures=0", check=False)
    check("and resets the count", failures.strip().endswith("=0"), failures)


def volume_screen_off():
    lock()
    wake()
    # 6: nothing playing.
    emu("key", "power")
    wait_screen(False, 5)
    time.sleep(1)
    # The VM's sink is PipeWire's Dummy Output, which keeps no volume, so
    # the shell's own word is what is checked.
    since = now()
    emu("key", "volumeup")
    time.sleep(0.4)
    emu("key", "volumeup")
    time.sleep(1.5)
    log = log_since(since, "wild.shell.power")
    check("screen off, nothing playing: the volume keys change nothing",
          "nothing playing: ignored" in log and "volume stepped" not in log, log)
    check("and the screen stays off", screen_on() is False)

    # 7: something playing.
    if "import ok" not in emu("user", "python3 -c 'import gi; print(\"import ok\")' 2>&1 || true", check=False):
        print("SKIP no python3-gi in the guest for the test player")
        return
    emu("user", "mkdir -p /tmp/lp")
    emu("push", os.path.join(HERE, "mpris_player.py"), "/tmp/lp")
    emu("sh", "chmod -R a+rX /tmp/lp")
    emu("user", "(nohup python3 /tmp/lp/mpris_player.py >/dev/null 2>&1 &)")
    time.sleep(3)
    since = now()
    emu("key", "volumedown")
    time.sleep(0.5)
    emu("key", "volumedown")
    time.sleep(1.5)
    log = log_since(since, "wild.shell.power")
    check("screen off, music playing: the volume keys change media volume",
          log.count("media volume stepped -1") == 2, log)
    check("and the screen stays off", screen_on() is False)
    emu("user", "pkill -f /tmp/lp/mpris_player.py || true", check=False)
    wake()


def dim_and_grace():
    # 8: the 30 s timeout dims at 25 s; a touch while dimmed only wakes.
    lock()
    check("unlocks", unlock())
    time.sleep(1)
    emu("user", "gsettings set org.gnome.desktop.session idle-delay 30")
    start = uptime()
    end = time.monotonic() + 32
    dimmed = None
    while time.monotonic() < end:
        dim = [t for t, m in power_log() if m == "idle, dimming" and t >= start]
        if dim:
            dimmed = dim[0]
            break
        time.sleep(0.5)
    check("a 30 s timeout dims at 25 s", dimmed is not None and 23.5 <= dimmed - start <= 26.5,
          f"dimmed at {dimmed - start:.1f} s" if dimmed else "never dimmed")
    time.sleep(0.6)
    shot("lp-8-dimmed")
    # Home is in front: a tap on an app icon while dimmed must open nothing.
    emu("tap", W * 0.15, H * 0.3)
    time.sleep(2)
    s = state()
    check("the touch while dimmed only brightens it", s.get("app", "") == "" and s.get("panel") == "none"
          and screen_on() is True, str(s))
    check("and the dim is gone", not any(m == "idle, dimming" for t, m in power_log() if t > dimmed + 0.5)
          if dimmed else False)

    # 9: wake within the 5 s grace period after a timeout: no PIN.
    emu("user", "gsettings set org.gnome.desktop.session idle-delay 15")
    time.sleep(1)
    check("the timeout turns the screen off", wait_screen(False, 25))
    check("it fades first", "fading out" in [m for _, m in power_log()][-6:])
    check("and is still unlocked during the grace period", wait_state(1, locked=False)[0], str(state()))
    time.sleep(1.5)
    emu("key", "power")
    wait_screen(True, 5)
    time.sleep(1)
    check("waking within 5 s needs no PIN", wait_state(2, locked=False)[0], str(state()))
    shot("lp-9-woken-in-grace")
    # After the grace period: the PIN.
    check("the timeout again", wait_screen(False, 25))
    time.sleep(7)
    check("locked once the grace period is over", wait_state(2, locked=True)[0], str(state()))
    emu("key", "power")
    wait_screen(True, 5)
    # A power press locks at once.
    emu("user", "gsettings set org.gnome.desktop.session idle-delay 0")
    check("unlocks again", unlock())
    time.sleep(1)
    emu("key", "power")
    wait_screen(False, 5)
    time.sleep(1)
    emu("key", "power")
    wait_screen(True, 5)
    check("after a power press: the PIN", wait_state(3, locked=True)[0], str(state()))


def power_menu():
    lock()
    wake()
    # 11: the menu at the 500 ms mark of a hold, before the release, with H4.
    emu("user", "pkill -f 'dbus-[m]onitor' || true", check=False)
    emu("user", "(nohup dbus-monitor --session "
                "\"interface='org.sigxcpu.Feedback',member='TriggerFeedback'\" > /tmp/lp-fb.log 2>&1 &)",
        check=False)
    time.sleep(1)
    emu("key", "power:1500")
    time.sleep(0.5)
    log = power_log()
    press = [t for t, m in log if m == "power key"]
    held = [t for t, m in log if m == "power key held: power menu"]
    delta = held[-1] - press[-1] if press and held else None
    check("the menu opens at the 500 ms mark of the hold, before release",
          delta is not None and 0.45 <= delta <= 0.7, f"after {delta}")
    fb = emu("user", "cat /tmp/lp-fb.log", check=False)
    check("with H4", "wildos-lift" in fb, fb[-300:])
    emu("user", "pkill -f 'dbus-[m]onitor' || true", check=False)
    shot("lp-11-menu")

    # The power key closes it, the screen staying on.
    since = now()
    emu("key", "power")
    check("a power press closes the menu", wait_log("wild.shell.buttons", "power-menu=false", since))
    time.sleep(0.8)
    check("and leaves the screen on", screen_on() is True)

    # Volume keys do nothing under the menu.
    emu("key", "power:900")
    time.sleep(0.8)
    emu("key", "volumeup")
    time.sleep(1)
    check("volume keys are ignored under the menu", wait_state(1, hud="false")[0], str(state()))

    # 12: let go of the power-off slide at 80%: it springs back.
    since = now()
    emu("tap", *OFF_TILE)
    time.sleep(0.8)
    shot("lp-12-slide")
    emu("swipe", KNOB_X, SLIDE_Y, KNOB_X + TRAVEL * 0.8, SLIDE_Y, "--ms", 700)
    time.sleep(1.2)
    shot("lp-12-slide-released")
    check("letting go at 80% keeps the phone on", "powering off" not in log_since(since, "wild.shell.power"))
    check("the menu is still up", "power-menu=false" not in log_since(since, "wild.shell.buttons"))
    emu("tap", *OUTSIDE)
    wait_log("wild.shell.buttons", "power-menu=false", since)
    time.sleep(0.8)

    # Holding Restart offers safe mode.
    emu("key", "power:900")
    time.sleep(0.9)
    emu("swipe", *RESTART_TILE, *RESTART_TILE, "--ms", 900)
    time.sleep(0.8)
    shot("lp-safe-mode-offer")
    emu("tap", *OUTSIDE)
    time.sleep(0.8)

    # Require PIN to power off.
    set_conf("power/pinToPowerOff", "true")
    since = now()
    emu("key", "power:900")
    wait_log("wild.shell.buttons", "power-menu=true", since)
    time.sleep(0.8)
    emu("tap", *OFF_TILE)
    time.sleep(1)
    shot("lp-pin-to-power-off")
    emu("type", "000000")
    time.sleep(2)
    shot("lp-pin-to-power-off-wrong")
    emu("type", PIN)
    time.sleep(2)
    shot("lp-pin-to-power-off-right")
    emu("tap", *OUTSIDE)
    time.sleep(0.8)
    del_conf("power/pinToPowerOff")
    check("the phone is still on and locked after all that", screen_on() is True and wait_state(2, locked=True)[0])


def notification_and_camera():
    # A notification lights the locked screen for 8 s.
    lock()
    emu("user", "gsettings set org.gnome.desktop.session idle-delay 30")
    emu("key", "power")
    check("power turns the screen off", wait_screen(False, 5))
    time.sleep(1)
    since = now()
    emu("user", "gdbus call --session --dest org.freedesktop.Notifications --object-path "
                "/org/freedesktop/Notifications --method org.freedesktop.Notifications.Notify "
                "Test 0 '' Test 'A message' '[]' '{}' 5000")
    check("a notification lights the screen", wait_screen(True, 5), log_since(since, "wild.shell.power"))
    lit = [t for t, m in power_log() if m == "screen on"][-1]
    check("and it goes dark again after about 8 s", wait_screen(False, 15))
    gone = [t for t, m in power_log() if m == "screen off"][-1]
    check("8 s, not the lock screen's 10", 7 <= gone - lit <= 9.5, f"{gone - lit:.1f} s")
    wake()

    # The camera in front: the volume keys are its shutter, and the screen
    # stays on.
    emu("user", "gsettings set org.gnome.desktop.session idle-delay 0")
    check("unlocks", unlock())
    time.sleep(1)
    emu("key", "power", "power")
    ok, s = wait_state(10, locked=False, app="org.wildos.Camera")
    check("two presses open the camera", ok, str(s))
    time.sleep(2)
    since = now()
    emu("key", "volumeup")
    check("a volume key is the camera's shutter", wait_log("wild.shell.power", "taken by the camera", since, 5),
          log_since(since, "wild.shell.power"))
    check("and shows no volume bar", wait_state(1, hud="false")[0])
    emu("user", "gsettings set org.gnome.desktop.session idle-delay 15")
    time.sleep(20)
    check("the camera keeps the screen on past a 15 s timeout", screen_on() is True)
    emu("user", "gsettings set org.gnome.desktop.session idle-delay 0")
    emu("user", "pkill -f '^/usr/bin/wild-[c]amera' || true", check=False)
    time.sleep(1.5)


def ok_key():
    # A PIN that does not confirm itself gets an OK key in the bottom-left
    # slot once 4 digits are in (the PIN pad's grid, 440 x 956).
    lock()
    set_conf("lock/pinLength", "6")
    set_conf("lock/autoConfirm", "false")
    open_pad()
    emu("type", PIN)
    time.sleep(2)
    s = state()
    check("with auto-confirm off, six digits do not unlock by themselves", s.get("locked") == "true"
          and s.get("pin") == str(len(PIN)), str(s))
    shot("lp-ok-key")
    emu("tap", 106, 649)
    check("OK unlocks", wait_state(8, locked=False)[0], str(state()))
    del_conf("lock/autoConfirm")


def wakeup_key(settle):
    """KEY_WAKEUP from a uinput keyboard in the guest (wakeup_key.py),
    pressed settle seconds from now: QEMU's keyboards cannot send it."""
    emu("sh", "(nohup python3 /tmp/lp/wakeup_key.py %s >/tmp/lp-wakeup.log 2>&1 &)" % settle)


def tap_to_wake():
    # The touch driver reports a tap with the panel off as KEY_WAKEUP.
    emu("user", "mkdir -p /tmp/lp")
    emu("push", os.path.join(HERE, "wakeup_key.py"), "/tmp/lp")
    lock()
    emu("key", "power")
    check("power turns the screen off", wait_screen(False, 5))
    time.sleep(2)
    since = now()
    wakeup_key(2.0)
    time.sleep(2.0)
    # The tap the driver woke for, still landing as the screen comes on.
    emu("tap", W / 2, H * 0.45)
    check("a tap (KEY_WAKEUP) wakes the screen", wait_screen(True, 5), log_since(since, "wild.shell.power"))
    check("woken as a tap", "tap, waking" in log_since(since, "wild.shell.power"))
    time.sleep(1.2)
    s = state()
    check("to the lock screen, still locked, the tap reaching nothing",
          s.get("locked") == "true" and s.get("stage") == "lock", str(s))
    shot("lp-tap-woken")

    set_conf("power/tapToWake", "false")
    emu("key", "power")
    wait_screen(False, 5)
    time.sleep(2)
    since = now()
    wakeup_key(1.0)
    time.sleep(3)
    check("with Tap to wake off the tap is ignored", screen_on() is False
          and "tap to wake is off: ignored" in log_since(since, "wild.shell.power"),
          log_since(since, "wild.shell.power"))
    del_conf("power/tapToWake")
    wake()


def main():
    emu("key", "esc")
    lock()
    wake()
    parts = (digits_under_overlays, volume_screen_off, power_menu, dim_and_grace, notification_and_camera, ok_key,
             tap_to_wake, lockout)
    only = sys.argv[1:]
    for part in parts:
        if only and part.__name__ not in only:
            continue
        try:
            part()
        except Exception as e:  # noqa: BLE001 - one part failing should not hide the rest
            check(f"{part.__name__} ran to the end", False, f"{type(e).__name__}: {e}")
        emu("user", "gsettings set org.gnome.desktop.session idle-delay 0", check=False)
    lock()
    return finish("lock-power")


if __name__ == "__main__":
    sys.exit(main())
