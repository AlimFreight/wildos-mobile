#!/usr/bin/env python3
"""Apps keep the screen on, and keep running while they do.

A small client (inhibit_client.py, run in an app scope as the launcher
would, so it has an app id) asks through xdg-desktop-portal's Inhibit, as
Maps does while navigating, then through org.freedesktop.ScreenSaver, as
browsers do. Each time the shell stops the screen timeout and puts the app
on wildos-perfd's keep list, and lets both go when the app quits.
"""

import os
import sys
import time

from emulib import HERE, check, emu, finish

APP = "org.wildos.InhibitTest"
PERF = "/run/user/1000/wildos/perf-state"


def power_log(since):
    return emu("sh", f"journalctl -b --no-pager -o cat --since @{since} SYSLOG_IDENTIFIER=wild-shell "
                     "| grep -E 'wild.shell.(power|inhibit)'", check=False)


def now():
    return emu("sh", "date +%s.%N").splitlines()[-1].strip()


def keep():
    out = emu("sh", f"grep '^keep=' {PERF} || true", check=False)
    return out.strip().partition("=")[2].split()


def wait(cond, timeout=8):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if cond():
            return True
        time.sleep(0.5)
    return False


def unit(mode):
    # A scope named as the shell names an app's (AppScope), so the portal
    # knows the app id from it.
    return f"app-wild-{APP}-{os.getpid() * 10 + (mode == 'portal')}.scope"


def run(mode):
    emu("user", f"(nohup systemd-run --user --quiet --scope --unit={unit(mode)} "
                f"python3 /tmp/inhibit/inhibit_client.py {mode} >/dev/null 2>&1 &)")


def stop(mode):
    emu("user", f"systemctl --user stop {unit(mode)} || true", check=False)


def main():
    if "import ok" not in emu("user", "python3 -c 'import gi; print(\"import ok\")' 2>&1 || true", check=False):
        print("SKIP no python3-gi in the guest for the test client")
        return finish("inhibit")
    emu("user", "mkdir -p /tmp/inhibit")
    emu("push", os.path.join(HERE, "inhibit_client.py"), "/tmp/inhibit")
    emu("sh", "chmod -R a+rX /tmp/inhibit")

    for mode, path in (("portal", "xdg-desktop-portal Inhibit"), ("screensaver", "org.freedesktop.ScreenSaver")):
        since = now()
        run(mode)
        check(f"{path}: the screen timeout stops", wait(lambda: "idle inhibited" in power_log(since)),
              power_log(since))
        check(f"{path}: the app is kept running in the background", wait(lambda: any(APP in k for k in keep())),
              f"keep={keep()}")
        since = now()
        stop(mode)
        check(f"{path}: quitting gives the screen timeout back", wait(lambda: "idle allowed" in power_log(since)),
              power_log(since))
        check(f"{path}: and takes it off the keep list", wait(lambda: not any(APP in k for k in keep())),
              f"keep={keep()}")
    return finish("inhibit")


if __name__ == "__main__":
    sys.exit(main())
