#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""A made-up modem.bin with Samsung's table layout, for the fake CP test."""
import os, struct, sys, zlib
out = sys.argv[1]
parts = [("BOOT", 65360), ("MAIN", 40000 + 3), ("VSS", 16384 * 2), ("APM", 100),
         ("NV_NORM", 2048), ("NV_PROT", 1024)]
names = ["TOC"] + [p[0] for p in parts] + ["OFFSET"]
data = b""; ents = []
off = 512
for n, sz in parts:
    b = os.urandom(sz)
    ents.append((n, off, 0, sz, zlib.crc32(b)))
    data += b; off += sz
toc = struct.pack("<12s5I", b"TOC", 0, 0, 512, 0, len(names))
for n, bo, mo, sz, crc in ents:
    toc += struct.pack("<12s5I", n.encode(), bo, mo, sz, crc, 0)
toc += struct.pack("<12s5I", b"OFFSET", 0, 0, 0, 0, 0)
toc = toc.ljust(512, b"\0")
open(out, "wb").write(toc + data)
