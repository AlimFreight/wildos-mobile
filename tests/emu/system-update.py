#!/usr/bin/env python3
"""Whole-system updates, end to end (docs/updates.md).

Starts from a guest booted from release A (slot a), then:

  1. publishes release B to an update directory served on the emulator's
     host (10.0.2.2:8780, tools/wild-release serve) and checks for it
  2. shows it in Settings > Updates, downloads it from there in the
     background, and checks Settings shows the progress and Restart to update
  3. restarts into B, which must pass the health check and be marked good
  4. publishes C, a copy of B whose shell exits at once
     (make-broken-release.sh), installs it and restarts into it; C must fail
     the health check, and the bootloader must return to B on its own
  5. writes over the system image in the slot C was in, makes that slot
     active, and checks dm-verity stops it from starting (back to B again)

and records what was downloaded (from the server's own log) and how long
each restart took, in build/emu-test/system-update.json.

    tools/emu.sh start (with WILDOS_EMU_IMAGE set to A's disk image), then
    docker exec NAME python3 tests/emu/system-update.py \\
        --b build/updates/release/B_VERSION --c-version C_VERSION

Without --b it does nothing, so `tools/emu.sh test` passes it by.
"""

import argparse
import json
import os
import subprocess
import sys
import time

from emulib import OUT, REPO, W, check, emu, finish, shot, state, unlock, wait_state

DEVICE = "qemu-x86"
PORT = 8780


def guest(cmd, timeout=120, check_rc=False):
    return emu("sh", cmd, "--timeout", timeout, check=check_rc)


def status():
    try:
        return json.loads(guest("/usr/lib/wildos/update/wild-update status"))
    except ValueError:
        return {}


def slot_info():
    out = guest("/usr/lib/wildos/update/slot info")
    info = {}
    for line in out.splitlines():
        parts = line.split()
        if parts and parts[0] in ("a", "b"):
            info[parts[0]] = dict(p.split("=") for p in parts[1:])
    return info


def version():
    return guest("sed -n 's/^IMAGE_VERSION=//p' /usr/lib/os-release").strip()


def current_slot():
    return guest("/usr/lib/wildos/update/slot current").strip()


def wait_ready(timeout=420):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        r = subprocess.run([sys.executable, os.path.join(REPO, "tools", "emu.py"), "wait",
                            "--timeout", "30"], capture_output=True, text=True)
        if r.returncode == 0:
            return True
    return False


def restart_and_time():
    """emu.py reboot, timed from the command to a logged-in guest."""
    t0 = time.monotonic()
    emu("reboot")
    time.sleep(5)
    ok = wait_ready()
    return ok, time.monotonic() - t0


def wait_for(pred, timeout, step=2.0):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        v = pred()
        if v:
            return v
        time.sleep(step)
    return None


SERIAL = "/tmp/wildos-emu/serial.log"


def serial_size():
    try:
        return os.path.getsize(SERIAL)
    except OSError:
        return 0


def serial_since(mark):
    with open(SERIAL, "rb") as f:
        f.seek(mark)
        return f.read().decode(errors="replace")


def drain():
    """emu.py writes the serial log as it reads the console; when it is
    idle, a short command makes it read what the guest printed."""
    if "ready" in emu("status", check=False):
        emu("sh", "true", "--timeout", 10, check=False)
    return True


def served_bytes(log, since):
    total = 0
    try:
        with open(log) as f:
            for line in f:
                e = json.loads(line)
                if e["t"] >= since:
                    total += e["bytes"]
    except FileNotFoundError:
        pass
    return total


def publish(repo, release, notes):
    cmd = [sys.executable, os.path.join(REPO, "tools", "wild-release"), "publish",
           "--repo", repo, "--release", release]
    for n in notes:
        cmd += ["--notes", n]
    r = subprocess.run(cmd, capture_output=True, text=True)
    check(f"publish {os.path.basename(release)}", r.returncode == 0, r.stderr[-400:])
    return json.loads(r.stdout) if r.returncode == 0 else {}


def primary_button_y():
    """Where the page's primary button (the accent gradient) is, from a
    screenshot: the first run of bright, coloured pixels down the middle."""
    png = shot("button-probe")
    ppm = png[:-4] + ".ppm"
    subprocess.run(["convert", png, ppm], check=True)
    data = open(ppm, "rb").read()
    os.remove(ppm)
    parts = data.split(maxsplit=4)
    width, height, px = int(parts[1]), int(parts[2]), parts[4]
    x = width // 2 - 60
    run = []
    for y in range(120, height - 60):
        i = (y * width + x) * 3
        r, g, b = px[i], px[i + 1], px[i + 2]
        if r + g + b > 400 and max(r, g, b) - min(r, g, b) > 40:
            run.append(y)
        elif run:
            break
    return (run[0] + run[-1]) // 2 if len(run) > 20 else None


def open_updates():
    """Settings on its Updates page, in front, as a person would see it."""
    if state().get("locked") == "true":
        unlock()
    emu("user", "systemctl --user stop test-wild-settings 2>/dev/null; pkill -x wild-settings; true", check=False)
    # Started by the user's service manager, as the shell starts apps: a
    # process from the serial console's session would not get polkit's
    # active-session permission for the Settings helper.
    for _ in range(3):
        emu("user", "systemd-run --user --quiet --collect --unit=test-wild-settings "
                "--setenv=XDG_CURRENT_DESKTOP=Wild:Phosh:GNOME --setenv=QT_WAYLAND_DISABLE_WINDOWDECORATION=1 "
                "--setenv=QT_QPA_PLATFORM=wayland --setenv=WAYLAND_DISPLAY=$WAYLAND_DISPLAY "
                "wild-settings --page updates")
        time.sleep(4)
        # Early in a session the compositor can still refuse a client.
        if emu("user", "systemctl --user is-active test-wild-settings", check=False) == "active":
            break
    wait_state(10, home=False, app="org.wildos.Settings")
    time.sleep(4)
    # The pointer has to enter the window before a press counts: a tap on
    # the page title, which does nothing.
    emu("tap", W - 60, 80)
    time.sleep(1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--a", help="release directory of A, published first as the release before")
    ap.add_argument("--b", help="release directory of B (tools/wild-release image)")
    ap.add_argument("--c-version", help="version to give the broken release C")
    ap.add_argument("--work", default=os.path.join(REPO, "build", "updates", "e2e"))
    a = ap.parse_args()
    if not a.b:
        print("system-update: SKIP (needs --b; see the docstring)")
        return 0
    b_info = json.load(open(os.path.join(a.b, "release.json")))
    b_version = b_info["version"]
    c_version = a.c_version or b_version + ".1"
    os.makedirs(OUT, exist_ok=True)
    results = {"b": b_version, "c": c_version}

    server_root = os.path.join(a.work, "server")
    repo = os.path.join(server_root, DEVICE)
    log = os.path.join(a.work, "access.log")
    subprocess.run(["rm", "-rf", a.work], check=True)
    os.makedirs(repo)

    a_version = version()
    results["a"] = a_version
    check("starts on A in slot a", current_slot() == "a", f"slot {current_slot()}, version {a_version}")
    info = slot_info()
    check("slot a is marked successful", info.get("a", {}).get("successful") == "1", str(info))

    # 1. B on the update server, after A (so the index knows what a phone
    # on A downloads).
    if a.a:
        publish(repo, a.a, ["The first release."])
    entry = publish(repo, a.b, ["Settings shows system updates: what is new, the download, "
                                "and Restart to update.",
                                "If an update does not start properly, the phone goes back "
                                "to the version before by itself."])
    results["b_estimate_from_a"] = entry.get("download", {}).get(a_version)
    results["b_bundle_bytes"] = entry.get("size")
    server = subprocess.Popen([sys.executable, os.path.join(REPO, "tools", "wild-release"), "serve",
                               "--repo", server_root, "--port", str(PORT), "--log", log],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        time.sleep(1)
        guest("/usr/lib/wildos/update/wild-update check", 60)
        st = status()
        check("the check offers B", (st.get("update") or {}).get("version") == b_version, str(st)[:300])

        # 2. Settings: offered, then downloading, then ready.
        open_updates()
        shot("updates-1-available")
        t0 = time.time()
        # The Download button sits under the banner (see the screenshot).
        y = primary_button_y()
        check("Settings shows the Download button", y is not None)
        emu("tap", W / 2, y or 254)
        got = wait_for(lambda: status().get("state") in ("downloading", "ready"), 20, 0.5)
        check("Download in Settings starts the download", bool(got), str(status())[:300])
        if not got:
            guest("systemctl start --no-block wildos-update-download.service")
        mid = wait_for(lambda: (s := status()).get("state") == "downloading" and s.get("progress", 0) >= 20, 120, 0.5)
        if mid:
            shot("updates-2-downloading")
        ready = wait_for(lambda: status().get("state") == "ready", 900, 2)
        dl_seconds = time.time() - t0
        check("B is installed in the other slot", bool(ready), str(status())[:300])
        results["download_a_to_b_bytes"] = served_bytes(log, t0)
        results["download_a_to_b_seconds"] = round(dl_seconds, 1)
        time.sleep(2)
        shot("updates-3-restart")
        info = slot_info()
        check("slot b is active with one try", info.get("b", {}).get("active") == "1"
              and info.get("b", {}).get("tries") == "1", str(info))

        # 3. Restart into B, from the button.
        y = primary_button_y()
        check("Settings shows Restart to update", y is not None)
        t_restart = time.monotonic()
        emu("tap", W / 2, y or 254)
        time.sleep(3)
        emu("relogin")
        time.sleep(5)
        ok = wait_ready()
        secs = time.monotonic() - t_restart
        results["restart_into_b_seconds"] = round(secs, 1)
        check("restarts into B", ok and version() == b_version and current_slot() == "b",
              f"{version()} slot {current_slot()}")
        good = wait_for(lambda: slot_info().get("b", {}).get("successful") == "1", 300, 3)
        check("B passes the health check and is marked good", bool(good),
              guest("journalctl -b -o cat -u wildos-boot-health -u wildos-boot-good | tail -5"))
        results["b_health"] = guest("journalctl -b -o cat -u wildos-boot-health | tail -2")
        open_updates()
        shot("updates-4-on-b")

        # 4. A broken C: it starts but its shell never does.
        c_dir = os.path.join(a.work, "c")
        r = subprocess.run(["sh", os.path.join(REPO, "tests", "emu", "make-broken-release.sh"),
                            a.b, c_version, c_dir], capture_output=True, text=True)
        check("make the broken release C", r.returncode == 0, (r.stdout + r.stderr)[-600:])
        publish(repo, os.path.join(c_dir, "release", c_version), ["A release that is broken on purpose."])
        guest("/usr/lib/wildos/update/wild-update check", 60)
        t1 = time.time()
        guest("/usr/lib/wildos/update/wild-update download", 900)
        results["download_b_to_c_bytes"] = served_bytes(log, t1)
        check("C is installed in slot a", status().get("state") == "ready", str(status())[:300])
        t2 = time.monotonic()
        mark = serial_size()
        emu("reboot")
        time.sleep(5)
        # C fails its health check and restarts the phone, maybe while
        # emu.py is still logging in; the bootloader then finds slot a out
        # of tries and starts B. The serial console shows each step.
        fell_back = wait_for(lambda: drain() and "falling back to slot b" in serial_since(mark), 900, 5)
        log = serial_since(mark)
        check("restarts into C (slot a)", "abl: slot a is new" in log, log[-300:])
        check("C fails its health check", "not healthy" in log or "falling back" in log, log[-300:])
        check("the bootloader returns to slot b", bool(fell_back), log[-300:])
        if not wait_ready(60):
            emu("relogin")
            time.sleep(5)
        back = wait_ready(600) and version() == b_version and current_slot() == "b"
        results["rollback_seconds"] = round(time.monotonic() - t2, 1)
        check("the phone returns to B by itself", back, f"{version()} slot {current_slot()}")
        info = slot_info()
        check("slot a is marked unbootable", info.get("a", {}).get("unbootable") == "1", str(info))
        results["c_health"] = guest("journalctl -b -1 -o cat -u wildos-boot-health | tail -3")
        st = status()
        check("Settings is told the update did not start", (st.get("result") or {}).get("kind") == "rolled-back",
              str(st)[:300])
        open_updates()
        shot("updates-5-rolled-back")

        # 5. A changed system image does not start.
        guest("dev=$(/usr/lib/wildos/update/slot node system_a); "
              "dd if=/dev/urandom of=$dev bs=4096 seek=1 count=256 conv=notrunc 2>/dev/null; sync; "
              "/usr/lib/wildos/update/slot set-bits a 1 3 1 0 0; "
              "/usr/lib/wildos/update/slot set-bits b 0 1 0 1 0")
        emu("reboot")
        time.sleep(5)
        back = wait_ready(600) and current_slot() == "b"
        check("a tampered system image does not start (back on B)", back, current_slot())
        serial = open("/tmp/wildos-emu/serial.log", errors="replace").read()
        results["tamper_seen"] = "does not match its hash" in serial or "verity" in serial.lower()
    finally:
        server.terminate()
        with open(os.path.join(OUT, "system-update.json"), "w") as f:
            json.dump(results, f, indent=1)
        print(json.dumps(results, indent=1))
    return finish("system-update")


if __name__ == "__main__":
    sys.exit(main())
