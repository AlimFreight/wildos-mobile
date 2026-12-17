#!/usr/bin/python3
# Watch.wait must block while nothing relevant changes, even for a caller
# that clears and re-adds its watches on every pass (wild-privacy-guard
# camera), and must still wake on a real change. Linux only (inotify).
import os
import sys
import tempfile
import threading
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "lib"))
import wildos_shellconf as conf  # noqa: E402

d = tempfile.mkdtemp()
seat = os.path.join(d, "seat0")
cfg = os.path.join(d, "cfg", "shell.conf")
with open(seat, "w") as f:
    f.write("x")
w = conf.Watch()

passes = 0
t0 = time.process_time()
end = time.monotonic() + 2
while time.monotonic() < end:
    w.clear()
    w.add(seat)
    w.add(cfg)
    w.wait(0.5)
    passes += 1
cpu = time.process_time() - t0
print("passes in 2 s:", passes, "cpu s:", round(cpu, 3))
assert passes <= 6 and cpu < 0.2, "Watch.wait returns without a change: the caller spins"


def change():
    os.makedirs(os.path.dirname(cfg))
    with open(cfg, "w") as f:
        f.write("a")


w.clear()
w.add(seat)
w.add(cfg)
threading.Timer(0.3, change).start()
t = time.monotonic()
woke = w.wait(3)
print("woke:", woke, "after", round(time.monotonic() - t, 2), "s")
assert woke and time.monotonic() - t < 2, "a real change did not wake Watch.wait"
print("PASS")
