#!/usr/bin/env python3
"""Notification gestures (docs/gestures.md, Notifications).

In the pull-down: drag a group down to open it and up to close it, drag a
long notification down for its whole text; swipe part way and let go to
rest it aside on Snooze and Settings; Snooze takes it away and brings it
back when its time comes (the clock is moved on, then the screen turned
off and on, which is when the shell looks again); swipe all the way to
dismiss, a stacked group going whole; hold for the app's settings.

Cards are found from the shell's card trace (wild.shell.cards), which
gives each card's place on screen.
"""

import re
import sys
import time

from emulib import H, W, check, emu, expect, finish, lock, shot, state, unlock, wait_state
from power import wait_screen

S = W / 390
NOTIFY = ("gdbus call --session --dest org.freedesktop.Notifications "
          "--object-path /org/freedesktop/Notifications "
          "--method org.freedesktop.Notifications.Notify")
LONG = ("The 18:40 from Paddington is running about twenty minutes late after a signal fault "
        "near Reading. Your seat is still reserved, and the restaurant car is open from Didcot. "
        "We will send another message if anything changes before departure.")


def notify(app, summary, body, entry=""):
    hints = f"{{'desktop-entry': <'{entry}'>}}" if entry else "{}"
    out = emu("user", f"{NOTIFY} '{app}' 0 '' '{summary}' \"{body}\" '[]' \"{hints}\" 0")
    m = re.search(r"uint32 (\d+)", out)
    return int(m.group(1)) if m else None


def now():
    return emu("sh", "date +%s.%N").splitlines()[-1].strip()


def cards(since):
    """The latest place of every card traced since then: {id: dict}."""
    out = emu("sh", f"journalctl -b --no-pager -o cat --since @{since} SYSLOG_IDENTIFIER=wild-shell "
                    "| grep 'wild.shell.cards'", check=False)
    found = {}
    for line in out.splitlines():
        d = dict(re.findall(r"(\w+)=(\S*)", line.split("wild.shell.cards", 1)[-1]))
        if "id" in d:
            found[int(d["id"])] = d
    return found


def card(since, nid, timeout=5):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        c = cards(since).get(nid)
        if c:
            return {k: (int(v) if re.fullmatch(r"-?\d+", v) else v) for k, v in c.items()}
        time.sleep(0.4)
    return None


def count():
    return int(state().get("notifications", "0") or 0)


def open_shade():
    since = now()
    emu("swipe", 70, 4, 70, H * 0.6, "--ms", 400)
    expect("the pull-down opens", panel="shade")
    time.sleep(1.2)
    return since


def close_shade():
    emu("swipe", W / 2, H * 0.85, W / 2, H * 0.2, "--ms", 300)
    wait_state(3, panel="none")
    time.sleep(0.6)


def main():
    lock()
    if not unlock():
        check("unlocks", False)
        return finish("notifications")
    if state().get("panel") != "none":
        emu("tap", W / 2, H - 6)

    base = count()
    single = notify("Trains", "Your train is late", LONG)
    group = [notify("Messages", f"Sam {i}", f"Message {i} of three", "org.wildos.Messages") for i in (1, 2, 3)]
    expect("four notifications arrive", notifications=str(base + 4))
    time.sleep(5)  # the last banner leaves

    since = open_shade()
    head = card(since, group[-1])
    check("the group shows as a stack", head is not None and head.get("stacked") == "true", f"{head}")
    shot("notifications-1-shade")

    # Drag down on the stack: it opens, following the finger.
    if head:
        cx, cy = head["x"] + head["w"] // 2, head["y"] + head["h"] // 2
        since = now()
        emu("swipe", cx, cy, cx, cy + 110 * S, "--ms", 500)
        time.sleep(1.2)
        lower = card(since, group[0])
        check("dragging the stack down opens the group", lower is not None and lower.get("stacked") == "false",
              f"{lower}")
        shot("notifications-2-group-open")
        # And up on it closes it again.
        head = card(since, group[-1]) or head
        cx, cy = head["x"] + head["w"] // 2, head["y"] + head["h"] // 2
        since = now()
        emu("swipe", cx, cy, cx, cy - 110 * S, "--ms", 500)
        time.sleep(1.2)
        head = card(since, group[-1])
        check("dragging it up closes it", head is not None and head.get("stacked") == "true", f"{head}")

    # Drag down on the long one: its whole text.
    one = card("0", single)
    if one:
        cx, cy = one["x"] + one["w"] // 2, one["y"] + one["h"] // 2
        h0 = one["h"]
        since = now()
        emu("swipe", cx, cy, cx, cy + 110 * S, "--ms", 500)
        time.sleep(1.2)
        one = card(since, single)
        check("dragging a long notification down shows all of it", one is not None and one["h"] > h0,
              f"{one} was {h0}")
        shot("notifications-3-long-open")

    # Part way sideways: it rests aside on Snooze and Settings.
    one = card("0", single)
    if one:
        cx, cy = one["x"] + one["w"] // 2, one["y"] + one["h"] // 2
        emu("swipe", cx, cy, cx + 80 * S, cy, "--ms", 500)
        time.sleep(1)
        shot("notifications-4-snooze-and-settings")
        # Snooze, the first round button on the uncovered left.
        emu("tap", one["x"] + (14 + 23) * S - 12 * S, cy)
        time.sleep(0.8)
        shot("notifications-5-snooze-choices")
        before = count()
        # 15 min, the first choice under "Snooze ... for".
        emu("tap", one["x"] + (16 + 40) * S, one["y"] + (14 + 24 + 10 + 22) * S)
        ok, _ = wait_state(4, notifications=str(before - 1))
        check("Snooze takes it away", ok)

    # Swipe the stack all the way: the whole group goes.
    since_all = "0"
    head = card(since_all, group[-1])
    if head:
        before = count()
        cx, cy = head["x"] + head["w"] // 2, head["y"] + head["h"] // 2
        emu("swipe", cx, cy, cx + W * 0.75, cy, "--ms", 350)
        ok, _ = wait_state(4, notifications=str(before - 3))
        check("swiping the stack away dismisses the whole group", ok)
        shot("notifications-6-group-dismissed")

    close_shade()

    # The snoozed one comes back once its time has come.
    emu("sh", "timedatectl set-ntp false 2>/dev/null; date -s '+16 minutes' >/dev/null")
    emu("key", "power")
    wait_screen(False, 5)
    time.sleep(1)
    emu("key", "power")
    wait_screen(True, 5)
    ok, _ = wait_state(6, notifications=str(base + 1))
    emu("sh", "date -s '-16 minutes' >/dev/null")
    check("a snoozed notification comes back after its time", ok)
    check("unlocks", unlock())
    time.sleep(5)  # its banner leaves the top edge

    # Hold: the app's settings.
    since = open_shade()
    one = card(since, single)
    if one:
        cx, cy = one["x"] + one["w"] // 2, one["y"] + one["h"] // 2
        emu("swipe", cx, cy, cx, cy, "--ms", 1000)
        ok, s = wait_state(8, app="org.wildos.Settings")
        check("holding a notification opens its app's settings", ok, f"shell says {s}")
        time.sleep(1.5)
        shot("notifications-7-app-settings")
        emu("user", "pkill -f '^/usr/bin/wild-settings' || true", check=False)
    emu("user", f"gdbus call --session --dest org.freedesktop.Notifications --object-path "
                f"/org/freedesktop/Notifications --method org.freedesktop.Notifications.CloseNotification {single}",
        check=False)
    return finish("notifications")


if __name__ == "__main__":
    sys.exit(main())
