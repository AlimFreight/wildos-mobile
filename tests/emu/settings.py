#!/usr/bin/env python3
"""Settings (board v4): every section opens from home, by tapping its row
or through search, and Back returns; then key actions act on the system:
the Do not disturb switch, the Modes schedule script, Bedtime's user
timer, and a restic backup that restores a deleted file.

Settings runs with its page trace on (wild.settings.trace) and the test
reads which page is showing from its log.
"""

import re
import sys
import time

from emulib import H, W, check, emu, finish, lock, shot, unlock, wait_state

LOG = "/tmp/wild-settings-trace.log"
SEARCH_Y = 257
FIRST_RESULT_Y = 347

# Rows on screen when home opens: title and y (440x956).
VISIBLE = [("Wi-Fi and internet", 347), ("Connected devices", 420), ("Apps", 517),
           ("Notifications", 590), ("Sound and vibration", 663), ("Modes", 737),
           ("Display and text size", 834), ("Wallpaper and style", 907)]
# The rest, reached through search: query and the page title expected.
SEARCHED = [("privacy", "Privacy and security"), ("location", "Location"),
            ("passwords", "Passwords and passkeys"), ("battery", "Battery"),
            ("storage", "Storage"), ("updates", "Updates"), ("backup", "Backup and transfer"),
            ("safety", "Safety and emergency"), ("accessibility", "Accessibility"),
            ("system", "System"), ("about", "About phone"),
            ("hotspot", "Hotspot"), ("keyboard", "Keyboard"), ("bedtime", "Bedtime"),
            ("default", "Default apps"), ("time zone", "Time zone"), ("medical", "Medical information")]


def log():
    return emu("user", f"cat {LOG} 2>/dev/null", check=False)


def pages():
    return re.findall(r'page title="([^"]*)" depth=(\d+)', log())


def wait_page(title, depth, after, timeout=6):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        p = pages()
        if len(p) > after and p[-1] == (title, str(depth)):
            return True
        time.sleep(0.4)
    return False


def back_home():
    """One Back returns home; if a case went deeper, more Backs get there so
    the next case starts from home."""
    n = len(pages())
    emu("key", "ac_back")
    ok = wait_page("Settings", 1, n)
    for _ in range(4):
        p = pages()
        if not p or p[-1][1] == "1":
            break
        emu("key", "ac_back")
        time.sleep(1.2)
    time.sleep(0.9)
    return ok


def guest(cmd):
    return emu("user", cmd, check=False)


def main():
    lock()
    if not unlock():
        check("unlocks with the PIN", False)
        return finish("settings")

    # Settings is single-instance: a running one would take the launch.
    guest("pkill -x wild-settings; rm -f ~/.config/wildos/modes.conf ~/.config/mimeapps.list; "
          "gsettings set org.gnome.desktop.session idle-delay 0")
    guest(f"rm -f {LOG}; setsid env QT_LOGGING_RULES=wild.settings.trace.info=true "
          "XDG_CURRENT_DESKTOP=Wild:Phosh:GNOME QT_WAYLAND_DISABLE_WINDOWDECORATION=1 "
          "QT_QPA_PLATFORM=wayland QT_FORCE_STDERR_LOGGING=1 "
          f"wild-settings > {LOG} 2>&1 < /dev/null &")
    ok, _ = wait_state(10, home=False, app="org.wildos.Settings")
    check("Settings opens", ok)
    time.sleep(4)
    # Phoc drops a press that lands before the pointer has entered the new
    # window; a tap on the title area does it.
    emu("tap", W / 2, 100)
    time.sleep(0.5)
    shot("settings-home")

    for title, y in VISIBLE:
        n = len(pages())
        emu("tap", W / 2, y)
        opened = wait_page(title, 2, n)
        check(f"{title} opens from its row", opened)
        if opened:
            time.sleep(1.2)
            shot("settings-" + re.sub(r"[^a-z]+", "-", title.lower()).strip("-"))
            check(f"Back from {title} returns home", back_home())

    for query, title in SEARCHED:
        emu("tap", W / 2, SEARCH_Y)
        time.sleep(0.4)
        emu("key", "ctrl+a")
        emu("key", "backspace")
        emu("type", query)
        time.sleep(0.8)
        n = len(pages())
        emu("tap", W / 2, FIRST_RESULT_Y)
        opened = wait_page(title, 2, n)
        check(f"search \"{query}\" finds {title}", opened, f"pages {pages()[-2:]}")
        if opened:
            time.sleep(1.2)
            shot("settings-search-" + query.replace(" ", "-"))
        if pages() and pages()[-1][1] != "1":
            back_home()
    emu("tap", W / 2, SEARCH_Y)
    emu("key", "ctrl+a")
    emu("key", "backspace")
    emu("key", "ac_back")
    time.sleep(0.6)

    # Modes: the Do not disturb switch is shell.conf's, the one the shell
    # follows.
    n = len(pages())
    emu("tap", W / 2, 737)
    if wait_page("Modes", 2, n):
        time.sleep(1.2)
        before = guest("grep -s doNotDisturb ~/.config/wildos/shell.conf")
        emu("tap", 400, 190)
        time.sleep(1.2)
        after = guest("grep -s doNotDisturb ~/.config/wildos/shell.conf")
        check("the Do not disturb switch changes shell.conf", before != after and "doNotDisturb=" in after,
              f"{before!r} -> {after!r}")
        emu("tap", 400, 190)
        time.sleep(0.8)
        back_home()

    # A schedule that covers now: the timer is written and the script turns
    # Do not disturb on; a schedule that ends turns it off again.
    now = guest("date +%H:%M")
    hh, mm = (int(x) for x in now.split(":"))
    start = f"{(hh - 1) % 24:02d}:00"
    end = f"{(hh + 2) % 24:02d}:00"
    guest("sed -i '/^doNotDisturb=/d' ~/.config/wildos/shell.conf; rm -f ~/.local/state/wildos/modes-state; "
          f"printf '[dnd]\\nschedule=true\\nstart={start}\\nend={end}\\n' > ~/.config/wildos/modes.conf")
    guest("/usr/libexec/wild-settings/wild-modes")
    check("a schedule covering now turns Do not disturb on",
          "doNotDisturb=true" in guest("cat ~/.config/wildos/shell.conf"))
    guest(f"printf '[dnd]\\nschedule=true\\nstart={end}\\nend={(hh + 3) % 24:02d}:00\\n' > ~/.config/wildos/modes.conf")
    guest("/usr/libexec/wild-settings/wild-modes")
    check("when the schedule is over, it turns off what it turned on",
          "doNotDisturb=false" in guest("cat ~/.config/wildos/shell.conf"))

    # Bedtime's switch writes the timer Settings owns.
    emu("tap", W / 2, SEARCH_Y)
    emu("type", "bedtime")
    time.sleep(0.8)
    n = len(pages())
    emu("tap", W / 2, FIRST_RESULT_Y)
    if wait_page("Bedtime", 2, n):
        time.sleep(1.2)
        emu("tap", 400, 205)
        time.sleep(2.5)
        timer = guest("systemctl --user is-enabled wild-modes.timer; grep OnCalendar ~/.config/systemd/user/wild-modes.timer")
        check("Bedtime writes and enables wild-modes.timer", "enabled" in timer and "23:00" in timer, timer)
        emu("tap", 400, 205)
        time.sleep(2.5)
        check("turning Bedtime off removes the timer",
              guest("test -e ~/.config/systemd/user/wild-modes.timer && echo yes || echo no") == "no")
        back_home()
    emu("tap", W / 2, SEARCH_Y)
    emu("key", "ctrl+a")
    emu("key", "backspace")
    emu("key", "ac_back")

    # The backup itself: restic to a folder standing in for a mounted drive.
    pw = "correct horse battery"
    out = guest("set -e; rm -rf /tmp/wb && mkdir -p ~/Documents && echo precious > ~/Documents/keep.txt; "
                f"export RESTIC_PASSWORD='{pw}'; restic -q -r /tmp/wb init >/dev/null; "
                "restic -q -r /tmp/wb backup --tag wildos --exclude ~/.cache ~ >/dev/null; "
                "rm ~/Documents/keep.txt; "
                "restic -q -r /tmp/wb restore latest --target / >/dev/null; cat ~/Documents/keep.txt")
    check("restic backs up the home folder and restores a deleted file", out.endswith("precious"), out)

    emu("key", "ac_back")
    time.sleep(1)
    # Settings is single-instance: leave none running for the next suite.
    guest("pkill -x wild-settings")
    return finish("settings")


if __name__ == "__main__":
    sys.exit(main())
