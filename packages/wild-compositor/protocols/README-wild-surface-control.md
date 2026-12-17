# wild-surface-control-v1

The shell's handle on live app windows. The XML,
[wild-surface-control-v1.xml](wild-surface-control-v1.xml), is the reference;
this page is the why and the how.

## Why

On stock Phoc the shell can only draw its own layer surfaces. App windows sit
where Phoc puts them, so every transition is faked: app open grows a splash
card, the swipe home is decided first and played after, and recent apps shows
screenshots taken over screencopy. None of it tracks the finger.

Android solves this with SurfaceControl: the launcher is handed a "leash" on
each app's live surface and animates it in transactions that land in the same
frame as its own drawing. This protocol is that model on wlroots.

## Model

- `wild_surface_control_manager_v1` is a global only the shell can see. The
  compositor matches the client's executable (`/proc/PID/exe`) against an
  allowlist: `/usr/libexec/wild-shell` and `/usr/bin/wild-surface-demo` by
  default, or the colon separated paths in `WILD_SURFACE_CONTROL_CLIENTS`
  (set in the compositor's environment, for development). Flatpak and other
  sandboxed clients never see it.
- `get_toplevel_control(zwlr_foreign_toplevel_handle_v1)` gives a control for
  an app window. The shell already tracks windows through foreign toplevel
  management, so no new window list is needed.
- `get_layer_control(wl_surface)` gives a control for one of the shell's own
  layer surfaces, to move it in the same transaction or to stack windows
  above it.
- A control sends `geometry` (the window's own rectangle, where it is drawn
  when nothing is set) when it is made and whenever that changes, and `closed`
  when the window goes away.
- A `wild_surface_transaction_v1` collects `set_position`, `set_scale`,
  `set_crop`, `set_opacity`, `set_corner_radius`, `set_visible`,
  `place_above` and `reset` for any number of controls, then `apply`.

Transform: a point `p` of the window lands at
`position + (p - geometry.xy - crop.xy) * scale`. Without a position the
window stays where it is (scaled about its top-left). The crop and the corner
radius clip what is drawn, popups and shadows included.

## Sync

`apply(sync_surface)` with one of the shell's surfaces holds the transaction
until that surface's next commit is applied, then applies both in the same
compositor frame. Send the transaction before the commit it belongs to. In Qt
that is natural: update the gesture state and send the transaction on the GUI
thread, and the render thread's next frame (which shows the same state)
commits after it. If the surface does not commit within 100 ms the
transaction is applied anyway. With a null surface it applies at once.

The compositor draws only what it is told. It never animates by itself, so
the shell's spring and the window are one animation, driven by the shell's
frame callbacks (vsync).

## Effects in the compositor

- Drawn with the renderer's ordinary textured quad: destination box for
  position and scale, alpha for opacity, a clip region for the crop and
  rounded corners (rounded corners are one rectangle per pixel row, so they
  are not antialiased yet; see below). No extra render passes, no
  offscreen buffers.
- Damage: each transaction damages where the window was and where it is now.
  A window that redraws while moved damages its whole drawn rectangle. A still
  screen costs nothing: no wakeups, no repaints.
- Input: a window that is moved, scaled, cropped or hidden gets no pointer or
  touch input. The shell owns the gesture until it resets the control. A
  hidden shell surface gets no input either; a moved one still takes input
  where it would normally be, since the shell knows where it put it.
- Frame callbacks: hidden windows get none (and Phoc marks them suspended), so
  apps stop drawing. Shown windows get them even when covered, so recent apps
  can show live cards.
- Fullscreen: while any control is active the compositor draws the full
  stack (shell surfaces included) even over a fullscreen window, and direct
  scanout pauses. It resumes on the next frame after the last control resets.
- Stacking: `place_above(window, layer_control)` draws the window straight
  after that shell surface, for example over the home screen during the swipe
  home, or between the recents background and its labels.

## Thumbnails for recent apps

There is no thumbnail request: a control is the thumbnail. Place each open
window where its card is, scaled and rounded; the compositor samples the
window's current buffer every frame, so there is no screencopy round trip, no
copy and no extra memory. Windows not on screen keep their last buffer; ones
shown as cards get frame callbacks and stay live. An app that wildos-perfd
has frozen (D42) still shows as a card: the compositor draws its last
buffer without asking the app for anything.

## Version 2: system gestures (D66)

Bind `wild_surface_control_manager_v1` at version 2 to use these. Version 1
clients are unaffected.

### Back from the side edges (shell-a)

1. `get_edge_swipe` once at start-up, then `set_widths(24, 24)` (Android's
   24 dp; 0 turns an edge off). Only one claimer: a second one gets `cancel`
   and stays inert.
2. The compositor takes a touch that starts within the width of the left or
   right edge, on an app window, once it moves 10 units inwards before it
   moves 10 vertically. The app gets `wl_touch.cancel`; you get `begin(edge,
   time, x, y, app_id)` with where the finger went down, then `motion` for
   every move and `end` when it lifts. Taps, long presses and vertical
   scrolls at the edge stay the app's. Swipes that start on any shell
   surface (home, home bar, panels, lock screen) are never taken, so the
   home bar corners keep working. `cancel` means a second finger came down
   or the claim was dropped: treat it as a release short of the threshold.
3. Draw the arrow pill in your own surface from `motion`. Threshold, haptic
   tick and predictive back (shrinking the live window with a toplevel
   control and a transaction, as for the swipe home) are yours.
4. On a release past the threshold call `send_back(toplevel)` (null: the
   focused app). The compositor focuses the window if needed and presses
   and releases a key on it: Escape if the window has an open popup or is a
   dialog (a toplevel with a parent), XF86Back otherwise. `back_sent(key,
   app_id)` says which; app_id is "" if there was no app window.

With a mouse (the emulator) a press in the edge zone is held until the
motion decides, then replayed to the app if it was not a swipe (a mouse
press cannot be cancelled); a press held for 300 ms goes to the app.

`wild-gesture-test` (wild-compositor-demos) is a minimal claimer that sends
Back past 64 units, for trying this without the shell.

### Tap to wake (shell-d)

While every output is powered off (the shell's
`wlr-output-power-management` off), no touch or pointer input reaches any
client; keys still do, so the shell's power and volume grabs work. Two taps
within 300 ms, each shorter than 300 ms and within 48 units of each other,
are sent as `wake_double_tap(x, y)` to every bound manager. Turn the screen
on if Tap to wake is enabled. On hardware the touchscreen has to keep
reporting with the panel off; that is the kernel driver's job and is only
known on the 6T.

### Screenshots (shell-d)

No new request: wlr-screencopy (`zwlr_screencopy_manager_v1`; the shell
has client code for it from its old thumbnails) captures the next
composited frame.
`capture_output(0, output)`, shm buffer from `buffer`, `copy`, wait for
`ready`. Measured in the emulator: 2.4 ms mean, 7.3 ms worst over 20
captures of a still 440x956 screen (`wild-capture-test`). On the phone
expect up to one refresh (16.7 ms) more, since it waits for the next
frame. Over a fullscreen app wlroots holds a render lock while a capture
is pending, so that frame is composited rather than scanned out (not yet
seen on hardware). Capture first, then show the flash, so the flash is
not in the picture.

Power and volume keys reach the shell's phosh-private grabs before any app
in every state, fullscreen included: the compositor checks grabs before it
delivers a key, and has no keyboard-shortcuts-inhibit protocol through
which an app could take them.

## Not done yet

- Antialiased rounded corners need a shader (GLES renderer on the phone). The
  region clip is exact to the pixel but stair-stepped.
- Non-uniform scale and rotation are not offered. The shell's transitions do
  not need them yet.
- Shadows under moved windows are the shell's job (draw them in its own
  surface, in the same transaction).
- One compositor frame per sync commit. A shell that commits faster than the
  display refreshes just has its later transactions overwrite earlier ones.
