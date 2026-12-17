# wild-compositor

Wild OS's Wayland compositor: a fork of [Phoc](https://gitlab.gnome.org/World/Phosh/phoc)
0.46.0, the version the image runs, taken from Debian's `phoc 0.46.0-1` source
package. Everything Phoc does for phones stays (layer shell, phosh-private,
rotation, the on-screen keyboard, input quirks, session lock, idle), so
wild-shell runs on it unchanged. `README.md` is Phoc's own.

What Wild OS adds:

- **wild-surface-control-v1**, the shell's handle on live app windows, for
  gestures that track the finger. See
  [protocols/README-wild-surface-control.md](protocols/README-wild-surface-control.md).
  Code: `src/surface-control.c`, hooks in `src/render.c`, `src/output.c`,
  `src/desktop.c`, `src/server.c`, `src/layer-surface.c`, `src/view-child.c`.
- **Direct scanout when the shell is out of the way.** Phoc refuses to scan
  out a fullscreen app while any overlay layer surface exists, mapped or not;
  this only counts mapped ones.
- **System gestures** (D66): Back from the side edges, Tap to wake with the
  screen off, and no input to apps while it is off. `src/wild-input.c`.
- **The boot hand-over.** With `WILD_COMPOSITOR_BOOT_IMAGE_DIR` set (the
  session does), the first commit of each output shows black with
  `handover-WIDTH.png` from that directory, the frame Plymouth ended on,
  and nothing else is drawn until the shell's `wild-boot` layer surface maps
  (20 s at most). `src/wild-boot.c`, hooks in `src/output.c`,
  `src/render.c`, `src/layer-surface.c`.
- **The screen turning.** A transform change from wlr-output-management
  (the shell's rotation) keeps the last frame, holds it until the app in
  front has drawn at its new shape, then turns it out while the new frame
  turns in, drawn with GLES since wlroots' render pass only turns in
  quarter turns. `src/wild-rotate.c`, hooks in `src/output.c`.
- **Frame log.** `WILD_COMPOSITOR_FRAME_LOG=FILE` writes one line per output
  frame: `frame END_US DRAW_US DAMAGE_PX SCANNED_OUT SHELL_ANIMATING`, plus
  `skip` for frame events with nothing to draw and `scanout` lines when the
  reason scanout is or is not used changes. Off by default; costs one write
  per frame when on.

The binary is `/usr/bin/wild-compositor`. It takes Phoc's options, reads
`phoc.ini` and the `sm.puri.phoc` settings, and logs under Phoc's domains.
The meson project keeps Phoc's name so merging a newer Phoc stays a plain
merge.

## Running it

The session runs Phoc unless `/etc/wild-session.env` says
`WILD_COMPOSITOR=wild` (`packages/wild-shell/session/wild-session` reads it).
To build an image that runs it, add `DEVICE_COMPOSITOR=wild` to the device's
`devices/<device>/device.conf`: `tools/build.sh image` passes it to debos and
`image/scripts/setup-compositor.sh` writes the line. The package itself is
always installed; only that line turns it on.

## Building

`tools/build.sh packages -- wild-compositor`, like every package. The demo
clients are in a separate binary package that is only built with the
`pkg.wild-compositor.demos` profile, so they never reach the image by
accident:

    DEB_BUILD_PROFILES=pkg.wild-compositor.demos dpkg-buildpackage -us -uc -b

- `wild-surface-demo [--inset PX] [--fps N] [--log FILE] [--fallback]` swipes
  the live app window home from the bottom edge. `--inset 24` lifts its edge
  strip above wild-shell's home bar. `--fallback` (automatic on stock Phoc)
  moves a card it draws itself instead, the way the shell has to today.
  `--log` writes presentation feedback and gesture events. A tap on the strip
  shows every open window as a live, rounded card (recent apps without
  screenshots); tap again to close.
- `wild-gesture-test [--width 24] [--threshold 64]` claims both side edges,
  prints edge swipes and double taps made with the screen off, and sends
  Back past the threshold: the shell's side of D66 in 150 lines.
- `wild-capture-test [COUNT] [FILE.ppm]` times full-screen captures over
  wlr-screencopy.
- `wild-scanout-test [--dmabuf /dev/dri/cardN] [SECONDS]` shows a fullscreen
  window that redraws every frame, for checking direct scanout. Displays
  cannot scan out shared memory, so `--dmabuf` allocates GBM buffers the way
  a GPU-rendered app does.

## Measuring

`helpers/wild-measure/` has the scripts behind the numbers in
`docs/decisions.md` (D48). They run in
the guest and read `/proc` and the two logs above:

- `idle.sh NAME SECONDS`: CPU, wakeups (context switches, all threads) and
  RSS/PSS of a process over a window.
- `present.sh DEMO_LOG`: intervals between frames the display showed while a
  demo gesture or animation ran, from presentation feedback.
- `drawtimes.sh DEMO_LOG FRAME_LOG`: the compositor's own draw times, split
  into gesture frames and the rest.
