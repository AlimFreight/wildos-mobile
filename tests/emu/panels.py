#!/usr/bin/env python3
"""System panels and moments: the volume HUD from the hardware keys, the
pull-down (controls card and notifications, then the full quick controls,
by finger and by flick), Clear all, the permission prompt, and Close all
in recent apps.

The notifications and the permission question are sent over D-Bus the way
an app would send them; the volume keys come in as real key presses.
"""

import sys
import time

from emulib import H, W, check, emu, expect, finish, home_apps, home_icon, lock, state, unlock, wait_state

SCALE = W / 390
NOTIFY = ("gdbus call --session --dest org.freedesktop.Notifications "
          "--object-path /org/freedesktop/Notifications "
          "--method org.freedesktop.Notifications.Notify")


def swipe(x1, y1, x2, y2, ms=300):
    emu("swipe", x1, y1, x2, y2, "--ms", ms)


def notify(app, summary, body, actions="[]"):
    emu("user", f"{NOTIFY} {app} 0 '' '{summary}' '{body}' \"{actions}\" '{{}}' 0")


def main():
    lock()
    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("panels")
    if state().get("panel") != "none":
        emu("tap", W / 2, H - 6)
    expect("starts on home", home=True, panel="none")

    emu("key", "volumeup")
    expect("a volume key shows the volume HUD", hud=True)
    expect("the HUD leaves on its own", timeout=6, hud=False)
    emu("key", "volumedown")
    expect("the other volume key shows it too", hud=True)
    expect("and it leaves again", timeout=6, hud=False)

    # Counted from what an earlier suite left, as Clear all takes them all.
    before = int(state().get("notifications", "0"))
    for summary in ("Invoice ready", "Weekly digest", "Your order has shipped"):
        notify("Mail", summary, "Test notification")
    notify("Messages", "Sam", "Running ten minutes late", "['inline-reply', 'Reply']")
    expect("four notifications arrive", notifications=str(before + 4))
    time.sleep(5)  # let the last banner leave

    # The pull-down (D58): one pull for the controls card and notifications,
    # a second for the full quick controls.
    swipe(70, 4, 70, H * 0.6)
    expect("pulling down opens the pull-down", panel="shade")
    swipe(W / 2, H * 0.35, W / 2, H * 0.85, 500)
    expect("pulling down again opens the full quick controls", panel="controls")
    # "N Notifications", right of Edit controls under the opened card (no
    # music in the emulator), brings the list back (Shade board v3).
    card_open = 34 + 14 + 44 + 14 + 12 + 3 * 72 + 2 * 8 + 10 + 40 + 10 + 40 + 12
    emu("tap", (12 + 179 + 8 + 90) * SCALE, (card_open + 10 + 24) * SCALE)
    expect("the Notifications button folds the controls back", panel="shade")
    # Clear all, 22pt in at the right of the Notifications row, under the
    # folded card with its page dots (Controls board v3).
    card_folded = 34 + 14 + 44 + 14 + 12 + 2 * 72 + 8 + 8 + 6 + 10 + 40 + 10 + 40 + 12
    emu("tap", W - (22 + 40) * SCALE, (card_folded + 8 + 4 + 6 + 18) * SCALE)
    expect("Clear all empties the list", notifications="0")
    swipe(W / 2, H * 0.8, W / 2, H * 0.2)
    expect("swiping up closes the pull-down", panel="none")

    # Fast flicks, every step.
    swipe(W / 2, 4, W / 2, H * 0.5, 80)
    expect("a fast pull opens it", panel="shade")
    swipe(W / 2, H * 0.35, W / 2, H * 0.6, 80)
    expect("a fast flick down opens the full controls", panel="controls")
    swipe(W / 2, H * 0.9, W / 2, H * 0.7, 80)
    expect("a fast flick up folds them", panel="shade")
    swipe(W / 2, H * 0.8, W / 2, H * 0.6, 80)
    expect("and another closes it", panel="none")

    # The pencil, left of the cog in the header, opens Edit controls; Done
    # goes back to the pull-down opened out (Controls and EditControls v3).
    swipe(70, 4, 70, H * 0.6)
    expect("the pull-down opens for editing", panel="shade")
    emu("tap", (390 - 38 - 52) * SCALE, 71 * SCALE)
    expect("the pencil opens Edit controls", panel="editcontrols")
    emu("tap", 337 * SCALE, 72 * SCALE)
    expect("Done goes back to the opened pull-down", panel="controls")
    swipe(W / 2, H * 0.9, W / 2, H * 0.7, 80)
    expect("a flick up folds it", panel="shade")
    swipe(W / 2, H * 0.8, W / 2, H * 0.6, 80)
    expect("and another closes it again", panel="none")

    # The cog opens Settings the way its icon does, and the pull-down goes.
    swipe(70, 4, 70, H * 0.6)
    expect("the pull-down opens again", panel="shade")
    emu("tap", (390 - 38) * SCALE, 71 * SCALE)
    ok, s = wait_state(12, home=False, panel="none")
    check("the cog opens Settings over everything", ok and "Settings" in s.get("app", ""), str(s))
    emu("user", "pkill -x wild-settings; pkill -x gnome-control-center; true", check=False)
    expect("home comes back as Settings closes", timeout=8, home=True, panel="none")

    emu("user", "(gdbus call --session --timeout 120 --dest org.wildos.Shell.Portal "
                "--object-path /org/wildos/Shell/Permissions "
                "--method org.wildos.Shell.Permissions.Ask org.gnome.Settings microphone '' "
                "> /tmp/emu-answer 2>&1 &)")
    expect("an app's question raises the permission prompt", prompt=True)
    # Keep blocked is the last answer, just above the sheet's home bar.
    emu("tap", W / 2, H - 82)
    expect("answering puts the prompt away", prompt=False)
    answer = emu("user", "cat /tmp/emu-answer")
    check("Keep blocked answers deny", "deny" in answer, answer)

    s = state()
    if "org.gnome.Settings" in home_apps(s)[0]:
        emu("tap", *home_icon("org.gnome.Settings", s))
        expect("Settings opens", timeout=12, home=False, panel="none")
        swipe(W / 2, H - 6, W / 2, H - 6, 700)
        expect("holding the home bar shows recent apps", panel="recents")
        # Close all, under "Flick a card up to close it".
        emu("tap", W / 2, H - (56 + 22) * W / 390)
        expect("Close all closes every app and goes home", timeout=8, windows="0", home=True,
               panel="none")

    time.sleep(0.5)
    print(f"final state: {state()}")
    return finish("panels")


if __name__ == "__main__":
    sys.exit(main())
