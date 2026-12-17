#!/usr/bin/env python3
"""Settings > Notifications, applied by the shell (notifications.conf).

A blocked app's notifications never arrive; with history on, every other
notification is written to history.jsonl (mode 0600); a priority
conversation sorts above everything else and comes through Do not disturb.
The shell says it does all this in its capabilities file.
"""

import json
import sys
import time

from emulib import check, emu, expect, finish, lock, state, unlock
from notifications import NOTIFY, card, close_shade, open_shade

CONF = "/home/wild/.config/wildos/notifications.conf"
SHELL = "/home/wild/.config/wildos/shell.conf"
HISTORY = "/home/wild/.local/share/wildos/notifications/history.jsonl"
PRIORITY = "+447700900111"


def notify(app, summary, body, entry):
    out = emu("user", f"{NOTIFY} '{app}' 0 '' '{summary}' '{body}' '[]' \"{{'desktop-entry': <'{entry}'>}}\" 0")
    return int(out.split("uint32 ")[1].split(",")[0]) if "uint32 " in out else None


def count():
    return int(state().get("notifications", "0") or 0)


def main():
    caps = emu("user", "cat $XDG_RUNTIME_DIR/wildos/shell-capabilities", check=False)
    for key in ("notificationBlocking", "notificationHistory", "priorityConversations", "dndExceptions"):
        check(f"the shell lists {key}", f"{key}=true" in caps, caps)

    lock()
    check("unlocks", unlock())
    emu("user", f"rm -f {HISTORY}; printf '[General]\\nblocked=org.example.Blocked\\nhistory=true\\n"
                f"priorityConversations={PRIORITY}\\n' > {CONF}")
    base = count()

    notify("Blocked", "Should not show", "Nothing", "org.example.Blocked")
    time.sleep(1.5)
    check("a blocked app's notification does not arrive", count() == base)

    mail = notify("Mail", "Invoice ready", "From the shop", "org.gnome.Geary")
    expect("an ordinary one does", notifications=str(base + 1))
    lines = emu("user", f"cat {HISTORY} 2>/dev/null || true", check=False).splitlines()
    entries = [json.loads(l) for l in lines if l.startswith("{")]
    check("it is in the history", any(e.get("summary") == "Invoice ready" for e in entries), lines)
    check("the blocked one is not", not any(e.get("app") == "org.example.Blocked" for e in entries), lines)
    mode = emu("user", f"stat -c %a {HISTORY} 2>/dev/null || true", check=False).strip()
    check("the history is private (0600)", mode == "600", mode)

    # Do not disturb on: the priority conversation still sorts first.
    emu("user", f"grep -q '^doNotDisturb' {SHELL} && sed -i 's/^doNotDisturb=.*/doNotDisturb=true/' {SHELL} "
                f"|| sed -i 's/^\\[General\\]$/[General]\\ndoNotDisturb=true/' {SHELL}", check=False)
    time.sleep(1)
    sam = notify("Messages", "+44 7700 900111", "Are you on your way?", "org.wildos.Messages")
    later = notify("Mail", "Weekly digest", "News", "org.gnome.Geary")
    expect("both arrive", notifications=str(base + 3))
    time.sleep(5)
    since = open_shade()
    first, other = card(since, sam), card(since, later)
    check("the priority conversation sorts above newer notifications",
          first is not None and other is not None and first["y"] < other["y"], f"{first} {other}")
    close_shade()
    emu("user", f"sed -i 's/^doNotDisturb=.*/doNotDisturb=false/' {SHELL}", check=False)

    for nid in (mail, sam, later):
        if nid:
            emu("user", f"gdbus call --session --dest org.freedesktop.Notifications --object-path "
                        f"/org/freedesktop/Notifications --method org.freedesktop.Notifications.CloseNotification {nid}",
                check=False)
    emu("user", f"rm -f {CONF} {HISTORY}", check=False)
    return finish("notification-settings")


if __name__ == "__main__":
    sys.exit(main())
