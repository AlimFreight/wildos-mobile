#!/usr/bin/env python3
"""Render the Wild OS start-up animation assets for the Plymouth theme.

The animation is defined on the design canvas (board "Boot splash") as CSS
keyframes over a 14 s cycle on a 390 px wide phone. Plymouth script themes
cannot draw strokes, so the stroke animations are rendered here as frame
sequences; everything that only moves, scales or fades is a single sprite
that the theme script animates.

It also renders the pictures the stages around Plymouth draw so that each
hand-over shows the same frame (docs/architecture.md, "Boot and unlock"):
the logo the unlock screen leaves on screen, the frame the compositor starts
on, and the unlock screen's wallpaper. U-Boot's logo comes from start_logo()
too (devices/google-oriole/u-boot/logo.py).

Usage: render-boot.py OUT_DIR SCREEN_WIDTH
       render-boot.py --boot-assets OUT_DIR WALLPAPER SCREEN_WIDTH...
"""

import math
import os
import struct
import sys

import cairo

FPS = 30

# The W and the diamond, in the logo's own coordinates. The design draws them
# in an SVG with viewBox "18 -10.5 150 150" at 160 x 160 px.
W_PATH = [(37, 17), (50.34, 40), (64.75, 64.84), (79.16, 40), (92.5, 17), (105.84, 40),
          (134.26, 89), (120.76, 112.28), (92.5, 63.55), (64.91, 111.12), (23.66, 40)]
DIAMOND = [(148.5, 17), (162, 40), (148.5, 63), (135, 40)]
VIEW_X, VIEW_Y, VIEW_SIZE, LOGO_PX = 18, -10.5, 150, 160
PATH_LEN = 441.0  # stroke-dasharray length used by the design

# Sprites are drawn on a canvas covering this part of the logo's coordinate
# space, with room round the W for the trace's glow.
CANVAS_X0, CANVAS_Y0, CANVAS_X1, CANVAS_Y1 = 0, -40, 240, 150

BAR_TRACK = (0x3a / 255, 0x3b / 255, 0x40 / 255)
# Plymouth's bar stops short of this and the shell's BootFinish.qml carries
# on from it (its barFill starts here), so the bar only ever moves forward.
BAR_CAP = 0.78
# The fill's opacity once the trace runs, as BootFinish.qml takes it over.
FILL_DIM = 0.1


class Canvas:
    def __init__(self, scale):
        self.scale = scale
        self.w = math.ceil((CANVAS_X1 - CANVAS_X0) * scale)
        self.h = math.ceil((CANVAS_Y1 - CANVAS_Y0) * scale)

    def surface(self):
        surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, self.w, self.h)
        cr = cairo.Context(surf)
        cr.scale(self.scale, self.scale)
        cr.translate(-CANVAS_X0, -CANVAS_Y0)
        return surf, cr


def path(cr, points):
    cr.move_to(*points[0])
    for p in points[1:]:
        cr.line_to(*p)
    cr.close_path()


def logo_gradient():
    g = cairo.LinearGradient(0, 17, 0, 113)
    g.add_color_stop_rgb(0, 0xb4 / 255, 0xca / 255, 0xff / 255)
    g.add_color_stop_rgb(0.5, 0x7d / 255, 0x97 / 255, 0xec / 255)
    g.add_color_stop_rgb(1, 0xf0 / 255, 0xa3 / 255, 0xae / 255)
    return g


def trace_gradient():
    g = cairo.LinearGradient(20, 0, 165, 0)
    g.add_color_stop_rgb(0, 0xcf / 255, 0xdc / 255, 0xff / 255)
    g.add_color_stop_rgb(0.5, 1, 1, 1)
    g.add_color_stop_rgb(1, 0xff / 255, 0xd2 / 255, 0xc8 / 255)
    return g


def glow_stroke(cr, points, dash, offset, width, source, glow):
    """A stroke with a soft glow, standing in for CSS drop-shadow."""
    cr.set_line_join(cairo.LINE_JOIN_ROUND)
    cr.set_line_cap(cairo.LINE_CAP_ROUND)
    if glow:
        for w, a in ((9, 0.06), (6, 0.10), (3.5, 0.18), (2.2, 0.30)):
            path(cr, points)
            cr.set_dash(dash, offset)
            cr.set_line_width(w)
            cr.set_source_rgba(0xb9 / 255, 0xcf / 255, 1, a)
            cr.stroke()
    path(cr, points)
    cr.set_dash(dash, offset)
    cr.set_line_width(width)
    cr.set_source(source)
    cr.stroke()


def save(surf, out, name):
    surf.write_to_png(os.path.join(out, name))


def geometry(screen_width):
    """Where the sprites go on a screen this wide, in device pixels. The
    logo's 160 px box sits 250 px from the top of the 390 px wide design;
    the canvas origin is where logo unit (CANVAS_X0, CANVAS_Y0) lands."""
    px = screen_width / 390  # device pixels per design pixel
    scale = px * LOGO_PX / VIEW_SIZE  # device pixels per logo unit
    logo_left = (390 - LOGO_PX) / 2 * px
    logo_top = 250 * px
    return {
        "px": px,
        "scale": scale,
        "canvas_left": logo_left + (CANVAS_X0 - VIEW_X) * scale,
        "canvas_top": logo_top + (CANVAS_Y0 - VIEW_Y) * scale,
        "bar_top": (250 + LOGO_PX + 24 + 36) * px,
        "bar_w": round(150 * px),
        "bar_h": max(2, round(5 * px)),
    }


def start_logo(scale):
    """The logo before the PIN and as the PIN is accepted: the W and the
    diamond in full colour, on the sprite canvas. It is fill.png with
    diamond.png at rest, which is what Plymouth shows at those times."""
    surf, cr = Canvas(scale).surface()
    for points in (W_PATH, DIAMOND):
        path(cr, points)
        cr.set_source(logo_gradient())
        cr.fill()
    return surf


def bar(width, height, rgb, fill_width=None):
    """The progress bar's rounded track, or its fill fill_width px long."""
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, width, height)
    cr = cairo.Context(surf)
    w = width if fill_width is None else fill_width
    rad = height / 2
    if w >= height:
        cr.new_sub_path()
        cr.arc(w - rad, rad, rad, -math.pi / 2, math.pi / 2)
        cr.arc(rad, rad, rad, math.pi / 2, 3 * math.pi / 2)
        cr.close_path()
        cr.set_source_rgb(*rgb)
        cr.fill()
    return surf


def render(out, screen_width):
    os.makedirs(out, exist_ok=True)
    geom = geometry(screen_width)
    px, scale = geom["px"], geom["scale"]
    canvas = Canvas(scale)

    # Static sprites.
    surf, cr = canvas.surface()
    path(cr, W_PATH)
    cr.set_source(logo_gradient())
    cr.fill()
    save(surf, out, "fill.png")

    surf, cr = canvas.surface()
    path(cr, W_PATH)
    cr.set_line_join(cairo.LINE_JOIN_ROUND)
    cr.set_line_width(0.9)
    cr.set_source_rgba(201 / 255, 216 / 255, 1, 0.22)
    cr.stroke()
    save(surf, out, "base.png")

    # The diamond gets its own tight sprite so the script can place it by its
    # centre. It is 27 wide and 46 tall in the logo's units.
    dw = math.ceil(27 * scale) + 2
    dh = math.ceil(46 * scale) + 2
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, dw, dh)
    cr = cairo.Context(surf)
    cr.translate(dw / 2, dh / 2)
    cr.scale(scale, scale)
    cr.translate(-148.5, -40)
    path(cr, DIAMOND)
    cr.set_source(logo_gradient())
    cr.fill()
    save(surf, out, "diamond.png")

    # Progress bar: 150 x 5 design px, radius 3, track #3a3b40, fill white.
    save(bar(geom["bar_w"], geom["bar_h"], BAR_TRACK), out, "bar-track.png")
    save(bar(geom["bar_w"], geom["bar_h"], (1, 1, 1)), out, "bar-fill.png")

    # The travelling trace: a 64 unit dash looping every 1.75 s, linear. The
    # opening (outline drawing) is not played on the phone: the logo stands
    # from the bootloader to the PIN. The shell draws the outline completing.
    loop = 1.75
    frames = round(loop * FPS)
    for i in range(frames):
        offset = PATH_LEN * (1 - i / frames)
        surf, cr = canvas.surface()
        glow_stroke(cr, W_PATH, [64, 377], offset, 1.3, trace_gradient(), glow=True)
        save(surf, out, f"trace-{i:03d}.png")

    # Geometry the script needs, in device pixels relative to the canvas.
    def to_canvas(x, y):
        return ((x - CANVAS_X0) * scale, (y - CANVAS_Y0) * scale)

    dx, dy = to_canvas(148.5, 40)
    with open(os.path.join(out, "geometry.script"), "w") as g:
        g.write("# Generated by render-boot.py. Device pixels, design width 390.\n")
        g.write(f"geom.design_w = {390 * px:.2f};\n")
        g.write(f"geom.px = {px:.5f};\n")
        g.write(f"geom.canvas_left = {geom['canvas_left']:.2f};\n")
        g.write(f"geom.canvas_top = {geom['canvas_top']:.2f};\n")
        g.write(f"geom.diamond_cx = {dx:.2f};\n")
        g.write(f"geom.diamond_cy = {dy:.2f};\n")
        g.write(f"geom.bar_top = {geom['bar_top']:.2f};\n")
        g.write(f"geom.bar_cap = {BAR_CAP};\n")
        g.write(f"geom.fill_dim = {FILL_DIM};\n")
        g.write(f"geom.trace_frames = {frames};\n")
    return frames


def write_raw(surf, path):
    """wild-unlock's image format: uint32 width, uint32 height (little
    endian), then straight-alpha BGRA."""
    surf.flush()
    w, h, stride = surf.get_width(), surf.get_height(), surf.get_stride()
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


def handover_frame(screen_width):
    """What Plymouth's loading phase settles on, the frame the compositor
    shows until the shell draws (wild-compositor, src/wild-boot.c): the W
    dimmed under its faint outline, the diamond, the bar at BAR_CAP. Black,
    as wide as the screen and tall enough for the bar, top aligned."""
    geom = geometry(screen_width)
    scale = geom["scale"]
    x0, y0 = math.floor(geom["canvas_left"]), math.floor(geom["canvas_top"])
    bar_x = math.floor((screen_width - geom["bar_w"]) / 2)
    bar_y = math.floor(geom["bar_top"])
    height = bar_y + geom["bar_h"] + 2
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, screen_width, height)
    cr = cairo.Context(surf)
    cr.set_source_rgb(0, 0, 0)
    cr.paint()

    def layer(draw, alpha):
        piece, pcr = Canvas(scale).surface()
        draw(pcr)
        cr.set_source_surface(piece, x0, y0)
        cr.paint_with_alpha(alpha)

    def fill(pcr):
        path(pcr, W_PATH)
        pcr.set_source(logo_gradient())
        pcr.fill()

    def outline(pcr):
        path(pcr, W_PATH)
        pcr.set_line_join(cairo.LINE_JOIN_ROUND)
        pcr.set_line_width(0.9)
        pcr.set_source_rgba(201 / 255, 216 / 255, 1, 0.22)
        pcr.stroke()

    def diamond(pcr):
        path(pcr, DIAMOND)
        pcr.set_source(logo_gradient())
        pcr.fill()

    layer(fill, FILL_DIM)
    layer(outline, 1)
    layer(diamond, 1)
    cr.set_source_surface(bar(geom["bar_w"], geom["bar_h"], BAR_TRACK), bar_x, bar_y)
    cr.paint()
    cr.set_source_surface(bar(geom["bar_w"], geom["bar_h"], (1, 1, 1),
                              round(geom["bar_w"] * BAR_CAP)), bar_x, bar_y)
    cr.paint()
    return surf


def unlock_wallpaper(source, screen_width):
    """The unlock screen's background, as the lock screen's PIN layer draws
    it: the wallpaper cropped to a 9:20 screen, zoomed 1.06, blurred hard and
    dimmed with rgba(8, 9, 11, 0.45) (LockScreen.qml, pinLayer). Stored at an
    eighth of the size; blurred this much it scales back up cleanly."""
    from PIL import Image, ImageFilter

    width, height = screen_width, round(screen_width * 20 / 9)
    img = Image.open(source).convert("RGB")
    k = max(width / img.width, height / img.height) * 1.06
    img = img.resize((math.ceil(img.width * k), math.ceil(img.height * k)), Image.LANCZOS)
    left, top = (img.width - width) // 2, (img.height - height) // 2
    img = img.crop((left, top, left + width, top + height))
    # MultiEffect's blurMax 44 at the shell's 360 point width.
    img = img.filter(ImageFilter.GaussianBlur(radius=16 * width / 360))
    img = Image.blend(img, Image.new("RGB", img.size, (8, 9, 11)), 0.45)
    img = img.resize((width // 8, height // 8), Image.BOX)
    out = bytearray(struct.pack("<II", img.width, img.height))
    for r, g, b in img.getdata():
        out += bytes((b, g, r, 255))
    return bytes(out)


def crop(surf):
    """The smallest part of surf with anything in it, and its offset."""
    surf.flush()
    w, h, stride = surf.get_width(), surf.get_height(), surf.get_stride()
    data = bytes(surf.get_data())
    rows = [y for y in range(h) if any(data[y * stride + 3:y * stride + w * 4:4])]
    cols = [x for x in range(w) if any(data[x * 4 + 3 + y * stride] for y in rows)]
    x0, y0 = cols[0], rows[0]
    cw, ch = cols[-1] - x0 + 1, rows[-1] - y0 + 1
    out = cairo.ImageSurface(cairo.FORMAT_ARGB32, cw, ch)
    cr = cairo.Context(out)
    cr.set_source_surface(surf, -x0, -y0)
    cr.paint()
    return out, x0, y0


def render_boot_assets(out, wallpaper, widths):
    os.makedirs(out, exist_ok=True)
    for width in widths:
        geom = geometry(width)
        logo, dx, dy = crop(start_logo(geom["scale"]))
        write_raw(logo, os.path.join(out, f"logo-{width}.raw"))
        # Where the logo goes on a screen this wide, as Plymouth places it.
        with open(os.path.join(out, f"logo-{width}.pos"), "w") as f:
            f.write(f"{math.floor(geom['canvas_left']) + dx} {math.floor(geom['canvas_top']) + dy}\n")
        handover_frame(width).write_to_png(os.path.join(out, f"handover-{width}.png"))
        with open(os.path.join(out, f"unlock-wallpaper-{width}.raw"), "wb") as f:
            f.write(unlock_wallpaper(wallpaper, width))


if __name__ == "__main__":
    if len(sys.argv) >= 5 and sys.argv[1] == "--boot-assets":
        render_boot_assets(sys.argv[2], sys.argv[3], [int(w) for w in sys.argv[4:]])
    elif len(sys.argv) == 3:
        count = render(sys.argv[1], int(sys.argv[2]))
        print(f"rendered {count} frames")
    else:
        sys.exit(__doc__)
