#!/usr/bin/env python3
"""Boot a qemu-virt image headless and check it from the inside.

Logs in on the serial console, runs each check script as root, and takes a
screenshot. Check scripts print lines starting with PASS or FAIL; any FAIL,
a missing result or a blank screen fails the run.
"""

import argparse
import base64
import json
import os
import re
import socket
import subprocess
import sys
import tempfile
import time

PROMPT = "WILDOS-READY# "


class Serial:
    def __init__(self, path, log):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.connect(path)
        self.sock.settimeout(1.0)
        self.buf = ""
        self.log = log

    def read_some(self):
        try:
            data = self.sock.recv(65536)
        except socket.timeout:
            return
        if not data:
            raise EOFError("serial closed (QEMU exited?)")
        text = data.decode("utf-8", "replace")
        self.log.write(text)
        self.log.flush()
        self.buf += text

    def expect(self, pattern, timeout):
        rx = re.compile(pattern)
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            m = rx.search(self.buf)
            if m:
                out = self.buf[: m.end()]
                self.buf = self.buf[m.end():]
                return out
            self.read_some()
        raise TimeoutError(f"timed out after {timeout}s waiting for {pattern!r}")

    def send(self, line):
        self.sock.sendall((line + "\n").encode())


class Qmp:
    """QEMU's control socket. Every command carries an id and a deadline:
    screendump waits for the guest display to redraw, which a static screen
    may never do, so a reply can come late or not at all. Late replies are
    matched by id and dropped."""

    def __init__(self, path):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.connect(path)
        self.sock.settimeout(0.5)
        self.buf = b""
        self.next_id = 0
        self._read_message(10)
        self.cmd("qmp_capabilities")

    def _read_message(self, timeout):
        end = time.monotonic() + timeout
        while b"\n" not in self.buf:
            if time.monotonic() > end:
                return None
            try:
                data = self.sock.recv(65536)
            except socket.timeout:
                continue
            if not data:
                raise EOFError("QMP closed")
            self.buf += data
        line, self.buf = self.buf.split(b"\n", 1)
        return json.loads(line)

    def cmd(self, name, timeout=10, **args):
        self.next_id += 1
        my_id = self.next_id
        self.sock.sendall((json.dumps({"execute": name, "arguments": args, "id": my_id}) + "\n").encode())
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            msg = self._read_message(end - time.monotonic())
            if msg is None:
                break
            if msg.get("id") == my_id and ("return" in msg or "error" in msg):
                return msg
        return {"error": {"desc": f"{name} timed out"}}


def wait_for_socket(path, proc, timeout=30):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if os.path.exists(path):
            return
        if proc.poll() is not None:
            raise RuntimeError("QEMU exited before creating its sockets")
        time.sleep(0.2)
    raise TimeoutError(f"{path} never appeared")


def screen_lit_fraction(ppm_path):
    """Share of pixels that are clearly lit, sampled on a grid.

    Wild OS screens are mostly black by design, so mean brightness says
    little; a screen showing anything at all has some bright pixels.
    """
    with open(ppm_path, "rb") as f:
        data = f.read()
    parts = data.split(maxsplit=4)
    width, height = int(parts[1]), int(parts[2])
    pixels = parts[4]
    lit = count = 0
    for y in range(0, height, 4):
        row = y * width * 3
        for x in range(0, width, 4):
            i = row + x * 3
            if pixels[i] + pixels[i + 1] + pixels[i + 2] > 240:
                lit += 1
            count += 1
    return lit / max(count, 1)


class Recorder:
    """Saves a screenshot every `interval` seconds while the phone boots."""

    def __init__(self, out_dir, interval):
        self.dir = out_dir
        self.interval = interval
        self.last = 0.0
        self.n = 0
        if out_dir:
            os.makedirs(out_dir, exist_ok=True)

    def tick(self, qmp):
        if not self.dir or time.monotonic() - self.last < self.interval:
            return
        self.last = time.monotonic()
        path = os.path.join(self.dir, f"frame-{self.n:04d}.png")
        qmp.cmd("screendump", filename=path, format="png")
        self.n += 1

    def contact_sheet(self, path):
        """All frames, 12 to a row, as one image (ImageMagick, no fonts)."""
        if not self.dir or self.n == 0:
            return
        frames = [os.path.join(self.dir, f"frame-{i:04d}.png") for i in range(self.n)]
        frames = [f for f in frames if os.path.exists(f)]
        rows = []
        for r in range(0, len(frames), 12):
            row = os.path.join(self.dir, f"row-{r // 12:03d}.png")
            subprocess.run(["convert"] + frames[r:r + 12] +
                           ["-resize", "120x240", "-background", "black", "-gravity", "center",
                            "-extent", "120x240", "-bordercolor", "#404040", "-border", "2",
                            "+append", row], check=True)
            rows.append(row)
        subprocess.run(["convert"] + rows + ["-background", "#404040", "-append", path], check=True)
        for row in rows:
            os.remove(row)


def wait_for_login(serial, qmp, recorder, timeout):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if "login: " in serial.buf:
            return
        recorder.tick(qmp)
        serial.read_some()
    raise TimeoutError("no login prompt")


def disk_read_bytes(qmp):
    stats = qmp.cmd("query-blockstats").get("return", [])
    return sum(d["stats"]["rd_bytes"] for d in stats)


def type_text(qmp, text):
    for ch in text:
        qmp.cmd("send-key", keys=[{"type": "qcode", "data": ch}])
        time.sleep(0.15)
    qmp.cmd("send-key", keys=[{"type": "qcode", "data": "ret"}])


def unlock_disk(serial, qmp, pin, timeout, recorder):
    """Type the disk PIN once the unlock screen is waiting.

    Nothing reliable reaches the serial console from the unlock screen, so
    use disk reads instead: the kernel and initramfs come from the boot
    partition, then reads stop while the unlock screen waits. Once the PIN is
    right, the root filesystem is read heavily. Typing during a stall that is
    not the prompt is harmless; the keys are dropped.
    """
    end = time.monotonic() + timeout
    last = disk_read_bytes(qmp)
    stalled_since = time.monotonic()
    typed_at_bytes = None
    while time.monotonic() < end:
        serial.read_some()
        recorder.tick(qmp)
        if "login: " in serial.buf:
            return
        now_bytes = disk_read_bytes(qmp)
        if typed_at_bytes is not None and now_bytes - typed_at_bytes > 64 * 1024 * 1024:
            print("disk unlocked")
            return
        if now_bytes != last:
            last = now_bytes
            stalled_since = time.monotonic()
        elif time.monotonic() - stalled_since > 20 and last > 0:
            print("disk reads stalled; typing the disk PIN")
            type_text(qmp, pin)
            typed_at_bytes = now_bytes
            stalled_since = time.monotonic()
    raise TimeoutError("disk never unlocked")


def run_check(serial, path, timeout):
    script = open(path, "rb").read()
    b64 = base64.b64encode(script).decode()
    serial.send(": > /tmp/check.b64")
    serial.expect(re.escape(PROMPT), 30)
    for i in range(0, len(b64), 400):
        serial.send(f"printf %s '{b64[i:i + 400]}' >> /tmp/check.b64")
        serial.expect(re.escape(PROMPT), 30)
    serial.send("base64 -d /tmp/check.b64 > /tmp/check.sh && sh /tmp/check.sh 2>&1; echo CHECK-END")
    out = serial.expect(r"\nCHECK-END", timeout)
    results = re.findall(r"(PASS|FAIL) (.+?)\r?$", out, re.M)
    return results


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--user", default="wild")
    ap.add_argument("--password", default="1234")
    ap.add_argument("--boot-timeout", type=int, default=1200)
    ap.add_argument("--settle", type=int, default=60,
                    help="seconds to wait after login before the screenshot")
    ap.add_argument("--check", action="append", default=[])
    ap.add_argument("--disk-pin", default="",
                    help="development disk PIN, handed to the VM through fw_cfg")
    ap.add_argument("--arch", default="arm64", help="arm64 or amd64")
    ap.add_argument("--record", type=float, default=0,
                    help="screenshot every N seconds from power-on to login")
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    tmp = tempfile.mkdtemp()
    serial_path = os.path.join(tmp, "serial.sock")
    qmp_path = os.path.join(tmp, "qmp.sock")
    log = open(os.path.join(args.out, "serial.log"), "w")

    here = os.path.dirname(os.path.abspath(__file__))
    qemu = subprocess.Popen([
        os.path.join(here, "run-qemu.sh"), "--image", args.image, "--headless",
        "--serial", f"unix:{serial_path},server=on,wait=off",
        "--qmp", qmp_path,
    ] + (["--dev-pin", args.disk_pin] if args.disk_pin else []) + ["--arch", args.arch])

    failures = []
    started = time.monotonic()
    try:
        wait_for_socket(serial_path, qemu)
        wait_for_socket(qmp_path, qemu)
        serial = Serial(serial_path, log)
        qmp = Qmp(qmp_path)

        recorder = Recorder(os.path.join(args.out, "boot-frames") if args.record else "",
                            args.record)
        wait_for_login(serial, qmp, recorder, args.boot_timeout)
        serial.expect(r"login: ", 5)
        boot_secs = time.monotonic() - started
        print(f"login prompt after {boot_secs:.0f}s")
        serial.send(args.user)
        serial.expect(r"Password: ", 60)
        serial.send(args.password)
        serial.expect(r"\$ ", 120)
        # sudo once with the password, then a root shell with a fixed prompt.
        serial.send("sudo -S -i")
        serial.expect(r"password for", 30)
        serial.send(args.password)
        time.sleep(2)
        serial.send(f"PS1='{PROMPT}'; export TERM=dumb; stty -echo")
        serial.expect(re.escape(PROMPT), 60)

        print(f"settling {args.settle}s before checks")
        time.sleep(args.settle)

        for check in args.check:
            results = run_check(serial, check, 600)
            name = os.path.basename(check)
            if not results:
                failures.append(f"{name}: no results")
            for status, what in results:
                print(f"{status} {what}")
                if status == "FAIL":
                    failures.append(f"{name}: {what}")

        ppm = os.path.join(args.out, "screen.ppm")
        qmp.cmd("screendump", filename=ppm)
        time.sleep(1)
        png = os.path.join(args.out, "screen.png")
        subprocess.run(["convert", ppm, png], check=True)
        lit = screen_lit_fraction(ppm)
        os.remove(ppm)
        print(f"screenshot: {png} ({lit * 100:.2f}% of pixels lit)")
        if lit < 0.005:
            failures.append("screen is blank")

        if args.record:
            # Keep recording until the lock screen has settled.
            for _ in range(int(20 / args.record)):
                recorder.tick(qmp)
                time.sleep(args.record)
            try:
                recorder.contact_sheet(os.path.join(args.out, "boot-sheet.png"))
                print(f"recorded {recorder.n} frames; contact sheet: boot-sheet.png")
            except (OSError, subprocess.CalledProcessError) as e:
                print(f"recorded {recorder.n} frames; no contact sheet ({e})")

        serial.send("systemctl poweroff")
    except Exception as e:  # noqa: BLE001 - any error is a failed boot test
        failures.append(f"{type(e).__name__}: {e}")
    finally:
        try:
            qemu.wait(timeout=60)
        except subprocess.TimeoutExpired:
            qemu.kill()
        log.close()

    if failures:
        print("boot test FAILED:")
        for f in failures:
            print(f"  {f}")
        return 1
    print("boot test passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
