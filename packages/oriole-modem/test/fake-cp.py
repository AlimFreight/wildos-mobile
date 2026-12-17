#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""The CP side of the SIT boot download, on a raw pty, for testing wild-cbd.

    fake-cp.py MODEM_BIN NV_NORM NV_PROT -- wild-cbd ARGS... (DEV is appended as -d)
Checks every stage's bytes against the files and MAIN's CRC frame, answers as
the CP does, and exits 0 when wild-cbd finished the boot.
"""
import os, pty, struct, subprocess, sys, termios, tty, zlib

def msg(d, c, s, st): return (d << 12) | (c << 8) | (s << 4) | st

binp, nvn, nvp = sys.argv[1:4]
cmd = sys.argv[sys.argv.index("--") + 1:]
blob = open(binp, "rb").read()
toc = [struct.unpack_from("<12s5I", blob, i * 32) for i in range(16)]
count = toc[0][5]
ents = []
for i, t in enumerate(toc[:count]):
    name = t[0].rstrip(b"\0").decode()
    if name == "OFFSET":
        break
    ents.append((name, t[1], t[3], t[4]))
boot = [e[0] for e in ents].index("BOOT")
files = {"NV_NORM": open(nvn, "rb").read(), "NV_PROT": open(nvp, "rb").read()}

master, slave = pty.openpty()
tty.setraw(slave)
name = os.ttyname(slave)
p = subprocess.Popen(cmd + ["-d", name, "boot"], env=dict(os.environ))
buf = b""
def need(n):
    global buf
    while len(buf) < n:
        buf += os.read(master, 65536)
    out, buf = buf[:n], buf[n:]
    return out
def u32(): return struct.unpack("<I", need(4))[0]
def reply(v): os.write(master, struct.pack("<I", v))

for i, (n, boff, size, crc) in enumerate(ents):
    if i == boot:
        continue
    st = i + 1 if i < boot else i
    r = u32(); assert r == msg(0xA, 1, st, 0), (n, hex(r)); reply(msg(0xC, 1, st, 0))
    if size == 0 or n == "NV":
        continue
    want = files.get(n, blob[boff:boff + size])[:size]
    got = b""
    while len(got) < size:
        c, ln, tot, off = struct.unpack("<HHII", need(12))
        assert c == msg(0xA, 1, st, 0xB) and tot == size and off == len(got), (n, hex(c), tot, off)
        got += need(ln - 8)
        reply(msg(0xC, 1, st, 0xB))
    assert got == want, n
    if n == "MAIN":
        c, cr = struct.unpack("<II", need(8))
        assert c == msg(0xA, 3, st, 1) and cr == crc, (hex(c), hex(cr))
        reply(msg(0xC, 3, st, 0))
    r = u32(); assert r == msg(0xA, 1, st, 0xD), (n, hex(r)); reply(msg(0xC, 1, st, 0xD))
    print(f"fake-cp: {n} stage {st} ok ({size} bytes)")
r = u32(); assert r == msg(0xA, 4, 0, 0), hex(r); reply(msg(0xC, 4, 0, 0))
rc = p.wait()
print("fake-cp: finalize ok, wild-cbd exit", rc)
sys.exit(rc)
