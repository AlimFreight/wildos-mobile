#!/usr/bin/env python3
"""The login keyring opens with the PIN, and nothing else ever asks for it.

The phone logs in without a password, so the shell opens gnome-keyring's
default collection after each PIN unlock (keyring.h). From no keyring at
all, the first unlock makes one and it is on the bus at once, open.
gnome-keyring's own unlock dialog can never appear: the shell holds the
bus name its prompter (gcr-prompter) would start under, and refuses every
prompt.
"""

import re
import sys
import time

from emulib import check, emu, finish, lock, unlock

SECRETS = "gdbus call --session --dest org.freedesktop.secrets"
BUS = "gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus"
PROMPTER = "org.gnome.keyring.SystemPrompter"


def default_collection():
    out = emu("user", f"{SECRETS} --object-path /org/freedesktop/secrets "
                      "--method org.freedesktop.Secret.Service.ReadAlias default", check=False)
    m = re.search(r"objectpath '([^']+)'", out)
    return m.group(1) if m and m.group(1) != "/" else None


def locked(path):
    out = emu("user", f"{SECRETS} --object-path {path} --method org.freedesktop.DBus.Properties.Get "
                      "org.freedesktop.Secret.Collection Locked", check=False)
    return "true" in out


def prompter_pid():
    out = emu("user", f"{BUS} --method org.freedesktop.DBus.GetConnectionUnixProcessID {PROMPTER}", check=False)
    m = re.search(r"uint32 (\d+)", out)
    return m.group(1) if m else None


def main():
    # From nothing: no keyring on disk, the daemon started afresh.
    emu("user", "pkill -x gnome-keyring-d || true; sleep 1; rm -rf ~/.local/share/keyrings", check=False)
    lock()
    check("unlocks with the PIN", unlock())
    time.sleep(2)
    path = default_collection()
    check("the first unlock makes a default keyring, on the bus at once", path is not None)
    if not path:
        return finish("keyring")
    print(f"default collection {path}")
    check("and it is open", not locked(path))

    # The prompter's name is the shell's, and it says no.
    shell = emu("sh", "pgrep -x wild-shell | head -n 1", check=False).strip()
    check("the shell holds gnome-keyring's prompter name", prompter_pid() == shell, f"{prompter_pid()} vs {shell}")
    out = emu("user", f"gdbus call --session --dest {PROMPTER} --object-path /org/gnome/keyring/Prompter "
                      "--method org.gnome.keyring.internal.Prompter.BeginPrompting /org/wildos/test", check=False)
    check("and turns a prompt down", "NoPrompt" in out, out)

    # Locked again (as after a restart), an app asking gets no dialog.
    emu("user", f"{SECRETS} --object-path /org/freedesktop/secrets --method org.freedesktop.Secret.Service.Lock "
                f"\"['{path}']\"", check=False)
    check("the keyring can be locked", locked(path))
    out = emu("user", f"{SECRETS} --object-path /org/freedesktop/secrets --method org.freedesktop.Secret.Service.Unlock "
                      f"\"['{path}']\"", check=False)
    m = re.search(r"objectpath '(/org/freedesktop/secrets/prompt/[^']+)'", out)
    if m:
        emu("user", f"timeout 8 {SECRETS} --object-path {m.group(1)} "
                    "--method org.freedesktop.Secret.Prompt.Prompt ''", check=False)
        time.sleep(2)
    running = emu("sh", "pgrep -a gcr-prompter || true", check=False).strip()
    check("gnome-keyring's own unlock dialog does not appear", running == "", running)
    check("and the keyring stays locked", locked(path))

    # The PIN opens it again.
    lock()
    check("unlocks with the PIN again", unlock())
    time.sleep(2)
    check("the PIN opens the keyring", not locked(path))
    return finish("keyring")


if __name__ == "__main__":
    sys.exit(main())
