"""Helpers for the emulator's interaction tests (tests/emu/*.py).

The tests run inside the emulator container against a booted guest and talk
to it through tools/emu.py. The shell's state comes from its state trace
(wild.shell.state in the journal), which the VM images switch on.
"""

import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
EMU = [sys.executable, os.path.join(REPO, "tools", "emu.py")]
OUT = os.path.join(REPO, "build", "emu-test")
PIN = "123456"
W, H = 440, 956

failures = []


def emu(*args, check=True):
    r = subprocess.run(EMU + [str(a) for a in args], capture_output=True, text=True)
    if check and r.returncode != 0:
        raise RuntimeError(f"emu {' '.join(map(str, args))}: {r.stdout}{r.stderr}")
    return r.stdout.strip()


def shot(name):
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, name + ".png")
    emu("shot", path)
    return path


def check(what, ok, detail=""):
    print(f"{'PASS' if ok else 'FAIL'} {what}" + (f" ({detail})" if detail and not ok else ""))
    if not ok:
        failures.append(what)
        shot("fail-" + re.sub(r"[^a-z0-9]+", "-", what.lower()).strip("-"))


def state():
    """The shell's latest state line as a dict: locked, home, panel, app."""
    out = emu("sh", "journalctl -b --no-pager -o cat SYSLOG_IDENTIFIER=wild-shell "
                    "| grep 'wild.shell.state' | tail -n 1", check=False)
    line = out.splitlines()[-1] if out else ""
    return dict(re.findall(r"(\w+)=(\S*)", line.split("wild.shell.state", 1)[-1]))


def wait_state(timeout=5, **want):
    """Waits until every given field matches; returns the last state seen."""
    end = time.monotonic() + timeout
    s = {}
    while time.monotonic() < end:
        s = state()
        if all(s.get(k) == str(v).lower() if isinstance(v, bool) else s.get(k) == v
               for k, v in want.items()):
            return True, s
        time.sleep(0.4)
    return False, s


def expect(what, timeout=5, **want):
    ok, s = wait_state(timeout, **want)
    check(what, ok, f"wanted {want}, shell says {s}")
    # Let animations settle before the next gesture, as a person would.
    time.sleep(0.8)
    return ok


def lock():
    # The first-run welcome opens over home on a fresh image; the tests start
    # from a phone that has been set up.
    # Each suite starts from home with no apps open: apps an earlier suite
    # left running would come back in front after unlock, as on any phone.
    # Apps run in their own app-wild-*.scope (D57); background services such
    # as Phone and Messages do not.
    emu("user", "systemctl --user stop 'app-wild-*.scope' 2>/dev/null; "
                "pkill -f '^/usr/bin/wild-(camera|photos|settings|store)( |$)' || true")
    emu("user", "mkdir -p /home/wild/.config/wildos && touch /home/wild/.config/wildos/welcome-done; "
                "pkill -f 'wild-settings [-]-welcome' || true")
    emu("user", "gdbus call --session --dest org.gnome.ScreenSaver --object-path "
                "/org/gnome/ScreenSaver --method org.gnome.ScreenSaver.Lock")
    wait_state(5, locked=True)
    screen_stays_on()
    time.sleep(1)


def screen_stays_on():
    """The screen on and no timeout, so a slow test is not cut short by the
    phone going to sleep (tests/emu/power.py tests the timeout itself)."""
    emu("user", "gsettings set org.gnome.desktop.session idle-delay 0; "
                "gdbus call --session --dest org.gnome.ScreenSaver --object-path "
                "/org/gnome/ScreenSaver --method org.gnome.ScreenSaver.SimulateUserActivity "
                ">/dev/null 2>&1 || true", check=False)


def unlock():
    emu("swipe", W / 2, H * 0.7, W / 2, H * 0.3, "--ms", 300)
    time.sleep(1.2)
    emu("type", PIN)
    return wait_state(8, locked=False)[0]


def finish(name):
    if failures:
        print(f"{name}: {len(failures)} failed (screenshots in build/emu-test)")
        return 1
    print(f"{name}: passed")
    return 0


def home_apps(s=None):
    """Home's pages of desktop ids, from the state trace."""
    s = s or state()
    return [p.split(",") if p else [] for p in s.get("homeApps", "").split("|")]


def home_icon(app_id, s=None):
    """Screen point of an app's icon on home's first page (standard icon
    size), from the grid position the shell reports."""
    s = s or state()
    page = home_apps(s)[0]
    i = page.index(app_id)
    scale = W / 390
    cell = (390 - 16) / 4
    x = (8 + cell * (i % 4) + cell / 2) * scale
    y = int(s["grid"]) + (6 + 30 + (i // 4) * (97 + 8)) * scale
    return round(x), round(y)


def desktop_entry(app_id):
    """Name= and Exec= of an installed app's desktop file, or None."""
    f = f"/usr/share/applications/{app_id}.desktop"
    out = emu("sh", f"[ -f {f} ] && grep -m1 '^Name=' {f} | cut -d= -f2- && "
                    f"grep -m1 '^Exec=' {f} | cut -d= -f2-", check=False)
    lines = [l for l in out.splitlines() if l.strip()]
    if len(lines) < 2:
        return None
    return {"name": lines[-2].strip(), "exec": lines[-1].split()[0]}


def first_installed(app_ids):
    """The first of these apps the guest has, with its desktop entry."""
    for app_id in app_ids:
        entry = desktop_entry(app_id)
        if entry:
            return app_id, entry
    return None, None
