#!/usr/bin/env python3
"""Render the unlock screen's glyphs as raw BGRA for a given screen width.

The glyphs are the lock screen's (wild-shell's Glyphs.qml, drawn by
Glyph.qml on a 24 unit grid): the lock on the PIN pad's tile and the
backspace key. The logo and the wallpaper come from wildos-mobile-branding
(/usr/share/wildos/boot), which renders them with the start-up animation.

Usage: render-assets.py OUT_DIR SCREEN_WIDTH...
Format: uint32 width, uint32 height (little endian), then straight-alpha BGRA.
"""

import math
import os
import struct
import sys

import cairo


def write_raw(surf, path):
    surf.flush()
    w, h = surf.get_width(), surf.get_height()
    stride = surf.get_stride()
    data = bytes(surf.get_data())
    out = bytearray(struct.pack("<II", w, h))
    for y in range(h):
        row = data[y * stride:y * stride + w * 4]
        for x in range(0, w * 4, 4):
            b, g, r, a = row[x], row[x + 1], row[x + 2], row[x + 3]
            if 0 < a < 255:
                b, g, r = (min(255, c * 255 // a) for c in (b, g, r))
            out += bytes((b, g, r, a))
    with open(path, "wb") as f:
        f.write(out)


def glyph(size, stroke_width, draw):
    """A white line glyph on the 24 unit grid, round caps and joins."""
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size)
    cr = cairo.Context(surf)
    cr.scale(size / 24, size / 24)
    cr.set_line_width(stroke_width)
    cr.set_line_cap(cairo.LINE_CAP_ROUND)
    cr.set_line_join(cairo.LINE_JOIN_ROUND)
    cr.set_source_rgb(1, 1, 1)
    draw(cr)
    cr.stroke()
    return surf


def lock(cr):
    """Glyphs.lock: M6 11h12a2 2 0 0 1 2 2v7a2 2 0 0 1 -2 2h-12a2 2 0 0 1
    -2 -2v-7a2 2 0 0 1 2 -2z M8 11V7a4 4 0 0 1 8 0v4"""
    cr.move_to(6, 11)
    cr.line_to(18, 11)
    cr.arc(18, 13, 2, -math.pi / 2, 0)
    cr.line_to(20, 20)
    cr.arc(18, 20, 2, 0, math.pi / 2)
    cr.line_to(6, 22)
    cr.arc(6, 20, 2, math.pi / 2, math.pi)
    cr.line_to(4, 13)
    cr.arc(6, 13, 2, math.pi, 3 * math.pi / 2)
    cr.close_path()
    cr.move_to(8, 11)
    cr.line_to(8, 7)
    cr.arc(12, 7, 4, math.pi, 2 * math.pi)
    cr.line_to(16, 11)


def backspace(cr):
    """Glyphs.backspace: M21 5H9l-6 7 6 7h12a1 1 0 0 0 1-1V6a1 1 0 0 0-1-1z
    M17 9l-5 6M12 9l5 6"""
    cr.move_to(21, 5)
    cr.line_to(9, 5)
    cr.line_to(3, 12)
    cr.line_to(9, 19)
    cr.line_to(21, 19)
    cr.arc_negative(21, 18, 1, math.pi / 2, 0)
    cr.line_to(22, 6)
    cr.arc_negative(21, 6, 1, 0, -math.pi / 2)
    cr.close_path()
    cr.move_to(17, 9)
    cr.line_to(12, 15)
    cr.move_to(12, 9)
    cr.line_to(17, 15)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for width in (int(w) for w in sys.argv[2:]):
        s = width / 390
        # LockScreen.qml: the tile's lock is 22 at 1.9, PinPad.qml's
        # backspace 28 at 1.8.
        write_raw(glyph(round(22 * s), 1.9, lock), os.path.join(out, f"lock-{width}.raw"))
        write_raw(glyph(round(28 * s), 1.8, backspace), os.path.join(out, f"delete-{width}.raw"))


if __name__ == "__main__":
    main()
