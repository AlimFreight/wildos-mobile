#!/usr/bin/env python3
"""The permission prompt shows a Store app's own icon.

Store apps (wild-apps) install a desktop file and an icon under the user's
data folder, after the shell has started. The prompt finds the icon the
way the launcher does, also when the app is named by its scope or with
.desktop on the end. The icon here is a flat red square, so the screenshot
shows at once whether it was found.
"""

import sys
import time

from emulib import H, W, check, emu, expect, finish, lock, shot, unlock

APP = "org.wildos.PromptIconTest"
ICON = ('<svg xmlns="http://www.w3.org/2000/svg" width="128" height="128">'
        '<rect width="128" height="128" fill="#e5484d"/></svg>')


def ask(app_id):
    emu("user", "(gdbus call --session --timeout 60 --dest org.wildos.Shell.Portal "
                "--object-path /org/wildos/Shell/Permissions "
                f"--method org.wildos.Shell.Permissions.Ask '{app_id}' location '' > /dev/null 2>&1 &)")


def main():
    emu("user", "mkdir -p ~/.local/share/applications ~/.local/share/icons/hicolor/scalable/apps && "
                f"printf '%s' '{ICON}' > ~/.local/share/icons/hicolor/scalable/apps/{APP}.svg && "
                f"printf '[Desktop Entry]\nType=Application\nName=Icon Test\nExec=true\nIcon={APP}\n"
                f"X-WildOS-App=true\n' > ~/.local/share/applications/{APP}.desktop")
    time.sleep(2)
    lock()
    check("unlocks", unlock())
    for name, app_id in (("by desktop id", APP), ("by scope", f"app-wild-{APP}-4242.scope")):
        ask(app_id)
        expect(f"the prompt opens ({name})", prompt=True)
        time.sleep(1)
        path = shot(f"prompt-icon-{name.replace(' ', '-')}")
        # Keep blocked, the last answer.
        emu("tap", W / 2, H - 82)
        expect("and goes", prompt=False)
        print(f"look at {path}: the app icon should be a red square")
    emu("user", f"rm -f ~/.local/share/applications/{APP}.desktop "
                f"~/.local/share/icons/hicolor/scalable/apps/{APP}.svg", check=False)
    return finish("prompt-icon")


if __name__ == "__main__":
    sys.exit(main())
