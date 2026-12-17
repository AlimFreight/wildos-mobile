#!/usr/bin/env python3
"""Writes the natural app icons (assets/icons/*.svg) from the design canvas.

Blob shapes, flat colours and glyphs are copied from the Apps board. These
files are the colour look; the shell draws the other looks and shapes itself
(qml/icons.js), so keep the two in step. Drop shadows are left out of the
SVG (Qt's SVG renderer has no filters); the shell draws them.

Usage: make-icons.py OUT_DIR
"""

import os
import sys

PEBBLES = {
    "A": "M32 4C48 4 60 14 60 30C60 48 49 60 31 60C14 60 4 49 4 33C4 16 16 4 32 4Z",
    "B": "M30 5C45 3 59 12 60 28C61 45 52 58 35 60C18 62 5 52 4 35C3 19 14 7 30 5Z",
    "C": "M34 4C50 6 61 18 59 34C57 50 46 61 30 59C14 57 3 46 5 30C7 14 19 3 34 4Z",
    "D": "M28 6C42 2 58 10 60 26C62 42 54 57 38 60C22 63 6 54 4 38C2 22 14 10 28 6Z",
}

ICONS = {
    "phone": ("A", "#2bb274",
              '<path transform="translate(17 17) scale(1.25)" d="M22 16.9v3a2 2 0 0 1-2.2 2 19.8 19.8 0 0 1-8.6-3.1 19.5 19.5 0 0 1-6-6A19.8 19.8 0 0 1 2.1 4.2 2 2 0 0 1 4.1 2h3a2 2 0 0 1 2 1.7c.1 1 .4 1.9.7 2.8a2 2 0 0 1-.5 2.1L8 9.9a16 16 0 0 0 6 6l1.3-1.3a2 2 0 0 1 2.1-.4c.9.3 1.8.6 2.8.7a2 2 0 0 1 1.7 2z" fill="#fff"/>'),
    "messages": ("B", "#4d7fe7",
                 '<path d="M18 23a5 5 0 0 1 5-5h18a5 5 0 0 1 5 5v12a5 5 0 0 1-5 5H29l-8 6v-6.4A5 5 0 0 1 18 35z" fill="#fff"/><circle cx="25" cy="29" r="2.2" fill="#2f5fe0"/><circle cx="32" cy="29" r="2.2" fill="#2f5fe0"/><circle cx="39" cy="29" r="2.2" fill="#2f5fe0"/>'),
    "camera": ("C", "#353a49",
               '<circle cx="32" cy="32" r="14" fill="none" stroke="#fff" stroke-width="3.5"/><circle cx="32" cy="32" r="7" fill="#7fc3ff"/><circle cx="29.5" cy="29.5" r="2.2" fill="#fff" opacity="0.9"/><circle cx="46" cy="18" r="2.6" fill="#ffb37a"/>'),
    "photos": ("D", "#ff8281",
               '<path d="M16 44 L27 29 L34 37 L39 31 L48 44 Z" fill="#fff"/><circle cx="41" cy="21" r="5" fill="#fff"/>'),
    "browser": ("A", "#369bde",
                '<circle cx="32" cy="32" r="14.5" fill="none" stroke="#fff" stroke-width="3.2"/><path d="M40 24 L35.5 35.5 L24 40 L28.5 28.5 Z" fill="#fff"/><circle cx="32" cy="32" r="2" fill="#1d63d0"/>'),
    "mail": ("C", "#f7a442",
             '<rect x="16" y="21" width="32" height="23" rx="4" fill="#fff"/><path d="M18 23.5 L32 34 L46 23.5" stroke="#f08a24" stroke-width="2.8" fill="none" stroke-linecap="round" stroke-linejoin="round"/>'),
    "music": ("B", "#8c60e5",
              '<path d="M27 42 V22.5 L44 19 V38" stroke="#fff" stroke-width="3.6" fill="none" stroke-linecap="round" stroke-linejoin="round"/><circle cx="23.5" cy="42" r="5" fill="#fff"/><circle cx="40.5" cy="38" r="5" fill="#fff"/>'),
    "maps": ("D", "#5dc06d",
             '<path d="M32 49 C32 49 19 37.5 19 28.5 A13 13 0 0 1 45 28.5 C45 37.5 32 49 32 49 Z" fill="#fff"/><circle cx="32" cy="28.5" r="5" fill="#25a463"/>'),
    "calendar": ("A", "#ed5964",
                 '<text x="32" y="25" text-anchor="middle" font-family="Albert Sans, sans-serif" font-size="8.5" font-weight="700" fill="#fff" opacity="0.85" letter-spacing="1">FRI</text><text x="32" y="45" text-anchor="middle" font-family="Albert Sans, sans-serif" font-size="21" font-weight="700" fill="#fff">20</text>'),
    "contacts": ("A", "#46bdae",
                 '<circle cx="32" cy="26" r="7" fill="#fff"/><path d="M19 46 a13 11 0 0 1 26 0Z" fill="#fff"/>'),
    "store": ("D", "#c49bbc",
              '<path d="M20 27 H44 L41.5 46 H22.5 Z" fill="#fff"/><path d="M27 27 v-3 a5 5 0 0 1 10 0 v3" stroke="#fff" stroke-width="3.2" fill="none" stroke-linecap="round"/><path d="M32 31 L35 36 L32 41 L29 36 Z" fill="#c792b8"/>'),
    "settings": ("B", "#b1b8c9",
                 '<circle cx="32" cy="32" r="12" fill="none" stroke="#252729" stroke-width="5.5" stroke-dasharray="4.2 3.3"/><circle cx="32" cy="32" r="9.5" fill="#252729"/><circle cx="32" cy="32" r="4" fill="#e1e5ef"/>'),
    "calculator": ("B", "#ef7c2f",
                   '<path d="M20 25 H30 M25 20 V30 M35 25 H45 M21 35 L29 43 M29 35 L21 43 M35 37 H45 M35 42 H45" stroke="#fff" stroke-width="3.2" stroke-linecap="round"/>'),
    "clock": ("C", "#212225",
              '<circle cx="32" cy="32" r="15" fill="none" stroke="#fff" stroke-width="3.2"/><path d="M32 23 V32 L38.5 36" stroke="#ffb37a" stroke-width="3.2" fill="none" stroke-linecap="round" stroke-linejoin="round"/>'),
    "files": ("C", "#f3ad4a",
              '<path d="M16 24 a4 4 0 0 1 4-4 h8 l4 4 h12 a4 4 0 0 1 4 4 v12 a4 4 0 0 1-4 4 H20 a4 4 0 0 1-4-4Z" fill="#fff"/><rect x="16" y="28" width="32" height="3" fill="#ea8f22" opacity="0.35"/>'),
    "notes": ("D", "#f8d14f",
              '<path d="M21 24 H43 M21 31.5 H43 M21 39 H35" stroke="#7a5600" stroke-width="3.2" stroke-linecap="round"/>'),
    "voice": ("C", "#e86071",
              '<rect x="27" y="15" width="10" height="20" rx="5" fill="#fff"/><path d="M21 30 a11 11 0 0 0 22 0 M32 41 v7" stroke="#fff" stroke-width="3" fill="none" stroke-linecap="round"/>'),
    "update": ("B", "#46bdae",
               '<g transform="translate(14 14) scale(1.5)" fill="none" stroke="#fff" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"><path d="M21 12a9 9 0 1 1-3-6.7L21 8M21 3v5h-5"/></g>'),
}

TEMPLATE = """<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64">
<path d="{pebble}" fill="{colour}"/>
{glyph}
</svg>
"""


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for name, (shape, colour, glyph) in ICONS.items():
        with open(os.path.join(out, f"{name}.svg"), "w", encoding="utf-8", newline="\n") as f:
            f.write(TEMPLATE.format(colour=colour, pebble=PEBBLES[shape], glyph=glyph))


if __name__ == "__main__":
    main()
