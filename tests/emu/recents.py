#!/usr/bin/env python3
"""Recent apps close what the user closes.

Flicking a card up and Close all ask each app to close; an app still open
2 s later (a sandboxed Store app, an app that keeps running) has its scope
stopped, as Android ends it. Tested with Settings and, when the Store's
development repository can be served (build/apps-repo), a sandboxed app.
"""

import os
import subprocess
import sys
import time

from emulib import H, W, check, emu, expect, finish, home_icon, lock, state, unlock, wait_state

REPO = "/src/build/apps-repo"
SANDBOXED = "org.wildos.Calculator"


def serve_repo():
    """The development repository at 10.0.2.2:8766, as apps/README.md says."""
    if not os.path.isdir(REPO):
        return False
    if subprocess.run(["pgrep", "-f", "^python3 -m http.server 8766"], capture_output=True).returncode != 0:
        subprocess.Popen(["python3", "-m", "http.server", "8766", "--directory", REPO, "--bind", "0.0.0.0"],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        time.sleep(1)
    return True


def sandboxed_installed():
    if not emu("sh", "command -v wild-apps", check=False).strip():
        return False
    listed = emu("user", "wild-apps list", check=False)
    if SANDBOXED in listed:
        return True
    if not serve_repo():
        return False
    emu("user", f"wild-apps refresh >/dev/null 2>&1; wild-apps install {SANDBOXED} >/dev/null 2>&1; true",
        check=False, )
    return SANDBOXED in emu("user", "wild-apps list", check=False)


def open_app(app_id):
    before = int(state().get("windows", "0"))
    if app_id in state().get("homeApps", ""):
        emu("tap", *home_icon(app_id))
    else:
        # Not on home: started as the Store's Open does; it comes up
        # behind home, which is all a recent card needs.
        emu("user", f"gtk-launch {app_id} >/dev/null 2>&1 &", check=False)
    return wait_state(15, windows=str(before + 1))[0]


def recents():
    emu("swipe", W / 2, H - 6, W / 2, H - 6, "--ms", 900)
    return expect("holding the home bar shows recent apps", panel="recents")


def main():
    lock()
    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("recents")
    if state().get("home") != "true":
        emu("tap", W / 2, H - 6)
    expect("home", home=True, panel="none")

    apps = ["org.wildos.Settings"]
    if sandboxed_installed():
        apps.append(SANDBOXED)
    else:
        print("SKIP the sandboxed app: no development repository or wild-apps")
    for app in apps:
        check(f"{app} opens", open_app(app))
        if state().get("home") != "true":
            emu("tap", W / 2, H - 6)
        expect("home again", home=True, panel="none")
    windows = int(state().get("windows", "0"))
    check("the apps are open", windows >= len(apps), str(state()))

    # A flick up on the card in the middle closes that app.
    recents()
    emu("swipe", W / 2, H * 0.55, W / 2, H * 0.1, "--ms", 300)
    ok, s = wait_state(6, windows=str(windows - 1))
    check("flicking a card up closes that app", ok, str(s))
    expect("recent apps stay open", panel="recents")

    # Close all, under "Flick a card up to close it".
    emu("tap", W / 2, H - (56 + 22) * W / 390)
    ok, s = wait_state(6, windows="0")
    check("Close all closes every app", ok, str(s))
    expect("and goes home", home=True, panel="none")
    left = emu("user", "systemctl --user list-units --no-legend 'app-wild-*.scope'", check=False)
    check("no app scope is left running", "app-wild-org.wildos" not in left, left)
    return finish("recents")


if __name__ == "__main__":
    sys.exit(main())
