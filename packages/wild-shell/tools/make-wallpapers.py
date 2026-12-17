#!/usr/bin/env python3
"""Draws the wallpapers that have no photo yet (silk, nebula, dusk, copper,
amber) as fluid, paint-like fields in each wallpaper's colours.

The colours are the palettes the design derives from each wallpaper
(Style board, PAL). Ember is a photo and is not drawn here. The images are
1080 x 2340, the tallest phone screen we target; the shell crops them to
fill other screens.

Usage: make-wallpapers.py OUT_DIR   (needs numpy and Pillow)
"""

import os
import sys

import numpy as np
from PIL import Image, ImageFilter

W, H = 1080, 2340

PAL = {
    "silk": ["#d9c7ff", "#a98bff", "#ffc4d8", "#8fd3ff", "#ece8f4"],
    "nebula": ["#b18cff", "#7b5cff", "#ff8ad8", "#5fd0ff", "#e6e0ff"],
    "dusk": ["#ffb37a", "#ff6f8a", "#9c7bff", "#ffd98a", "#efe4dc"],
    "copper": ["#e8a273", "#c9773e", "#ffd2a8", "#8fb4ff", "#efe6dd"],
    "amber": ["#ffc46b", "#ff9a3d", "#ffe3a3", "#c58ee0", "#f1eadc"],
}

# How each one is drawn: lattice scale, warp strength, how much of the
# picture falls into shadow, and a vertical stretch for long folds.
STYLE = {
    "silk": dict(seed=11, scale=1.6, warp=1.1, bands=1.4, dark=0.18, gain=0.8, stretch=0.6, stars=False),
    "nebula": dict(seed=23, scale=2.0, warp=1.6, bands=1.1, dark=0.42, stretch=1.0, stars=True),
    "dusk": dict(seed=37, scale=1.4, warp=0.9, bands=1.3, dark=0.22, stretch=0.5, stars=False),
    "copper": dict(seed=41, scale=1.7, warp=1.3, bands=1.5, dark=0.30, stretch=0.8, stars=False),
    "amber": dict(seed=53, scale=1.6, warp=1.2, bands=1.5, dark=0.26, stretch=0.7, stars=False),
}


def rgb(h):
    h = h.lstrip("#")
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], dtype=np.float32) / 255


class Noise:
    """Smooth value noise on a random lattice, sampled anywhere."""

    def __init__(self, rng, size=256):
        self.size = size
        self.grid = rng.random((size, size)).astype(np.float32)

    def __call__(self, x, y):
        n = self.size
        x0 = np.floor(x).astype(np.int64)
        y0 = np.floor(y).astype(np.int64)
        fx = x - x0
        fy = y - y0
        fx = fx * fx * (3 - 2 * fx)
        fy = fy * fy * (3 - 2 * fy)
        x0 %= n
        y0 %= n
        x1 = (x0 + 1) % n
        y1 = (y0 + 1) % n
        g = self.grid
        a = g[y0, x0] + (g[y0, x1] - g[y0, x0]) * fx
        b = g[y1, x0] + (g[y1, x1] - g[y1, x0]) * fx
        return a + (b - a) * fy

    def fbm(self, x, y, octaves=5):
        total = np.zeros_like(x)
        amp, freq, norm = 0.5, 1.0, 0.0
        for i in range(octaves):
            total += amp * self(x * freq + i * 17.3, y * freq + i * 31.7)
            norm += amp
            amp *= 0.5
            freq *= 2.03
        return total / norm


def draw(name):
    st = STYLE[name]
    pal = [rgb(c) for c in PAL[name]]
    rng = np.random.default_rng(st["seed"])
    noise = Noise(rng)

    # Work at half size, then scale up: the field is smooth anyway.
    w, h = W // 2, H // 2
    ys, xs = np.mgrid[0:h, 0:w].astype(np.float32)
    x = xs / w * st["scale"]
    y = ys / w * st["scale"] * st["stretch"]

    # Domain warping (fbm of fbm) gives the folded, poured look.
    k = st["warp"]
    qx = noise.fbm(x, y, 4)
    qy = noise.fbm(x + 5.2, y + 1.3, 4)
    rx = noise.fbm(x + k * qx * 4 + 1.7, y + k * qy * 4 + 9.2, 4)
    ry = noise.fbm(x + k * qx * 4 + 8.3, y + k * qy * 4 + 2.8, 4)
    f = noise.fbm(x + k * rx * 4, y + k * ry * 4, 5)

    def norm(a):
        lo, hi = np.percentile(a, 1), np.percentile(a, 99)
        return np.clip((a - lo) / (hi - lo), 0, 1)

    f, qx, rx, ry = norm(f), norm(qx), norm(rx), norm(ry)

    # Marbled bands along the warped field, each band a palette colour.
    phase = (f * st["bands"] + rx * 0.6) % 1.0
    stops = [pal[1], pal[0], pal[2], pal[3], pal[1]]
    pos = phase * (len(stops) - 1)
    i = np.floor(pos).astype(np.int64)
    t = (pos - i)[..., None]
    t = t * t * (3 - 2 * t)
    lut = np.stack(stops)
    col = lut[i] * (1 - t) + lut[np.minimum(i + 1, len(stops) - 1)] * t

    # Light on the crests of the folds.
    crest = np.clip((ry - 0.7) * 3, 0, 1)[..., None] * 0.5
    col = col * (1 - crest) + pal[4][None, None] * crest

    # Shadow: broad parts fall to near black, as in the ember photo, with
    # soft edges and some depth inside the colour too.
    mask = norm(noise.fbm(x * 0.55 + k * rx * 1.5 + 40, y * 0.55 + k * ry * 1.5 + 40, 3))
    shade = np.clip((mask - st["dark"]) / 0.4, 0, 1)
    shade = shade * shade * (3 - 2 * shade)
    shade = 0.04 + 0.96 * shade * (0.55 + 0.45 * f)
    col = col * shade[..., None] * st.get("gain", 1.0)

    img = Image.fromarray((np.clip(col, 0, 1) * 255).astype(np.uint8))
    img = img.resize((W, H), Image.LANCZOS).filter(ImageFilter.GaussianBlur(1.2))

    if st["stars"]:
        a = np.asarray(img).astype(np.float32)
        srng = np.random.default_rng(st["seed"] + 1)
        n = 900
        sx = srng.integers(0, W, n)
        sy = srng.integers(0, H, n)
        b = srng.random(n) ** 3 * 200
        for px, py, v in zip(sx, sy, b):
            a[py, px] = np.minimum(255, a[py, px] + v)
        img = Image.fromarray(a.astype(np.uint8))

    # Fine grain, so flat areas do not band on the phone's panel.
    grain = np.random.default_rng(st["seed"] + 2).normal(0, 2.0, (H, W, 1))
    a = np.clip(np.asarray(img).astype(np.float32) + grain, 0, 255).astype(np.uint8)
    return Image.fromarray(a)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    names = sys.argv[2:] or list(PAL)
    for name in names:
        draw(name).save(os.path.join(out, f"{name}.jpg"), quality=88, optimize=True)
        print(name)


if __name__ == "__main__":
    main()
