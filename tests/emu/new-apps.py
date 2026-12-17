#!/usr/bin/env python3
"""A newly installed app goes on home by itself (home/addNewApps), with a
"new" dot until it is opened, and comes off home when uninstalled. Uses
the Store's development repository (build/apps-repo, apps/README.md)."""

import os
import subprocess
import sys
import time

from emulib import H, W, check, emu, expect, finish, lock, shot, state, unlock, wait_state

REPO = "/src/build/apps-repo"
APP = "org.wildos.Calculator"
HOME_CONF = "/home/wild/.config/wildos/home.conf"


def serve_repo():
    if not os.path.isdir(REPO):
        return False
    if subprocess.run(["pgrep", "-f", "^python3 -m http.server 8766"], capture_output=True).returncode != 0:
        subprocess.Popen(["python3", "-m", "http.server", "8766", "--directory", REPO, "--bind", "0.0.0.0"],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        time.sleep(1)
    return True


def on_home(s=None):
    s = s or state()
    return APP in s.get("homeApps", "").replace("|", ",").split(",")


def wait_home(want, timeout=15):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if on_home() == want:
            return True
        time.sleep(0.5)
    return False


def main():
    if not emu("sh", "command -v wild-apps", check=False).strip() or not serve_repo():
        print("SKIP no wild-apps or no development repository")
        return finish("new-apps")
    lock()
    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("new-apps")
    if state().get("home") != "true":
        emu("tap", W / 2, H - 6)
    expect("home", home=True, panel="none")

    emu("user", f"wild-apps remove {APP} >/dev/null 2>&1; true", check=False)
    check("before the install it is not on home", wait_home(False))
    emu("user", "wild-apps refresh >/dev/null 2>&1; true", check=False)
    emu("user", f"wild-apps install {APP} >/dev/null 2>&1; true", check=False, )
    check("installed, it goes on home by itself", wait_home(True))
    conf = emu("sh", f"cat {HOME_CONF}", check=False)
    check("and is marked new until opened", "newApps" in conf and APP in conf.split("newApps", 1)[1].splitlines()[0],
          conf)
    shot("new-apps-on-home")

    emu("user", f"wild-apps remove {APP} >/dev/null 2>&1; true", check=False)
    check("uninstalled, it comes off home", wait_home(False))
    return finish("new-apps")


if __name__ == "__main__":
    sys.exit(main())
