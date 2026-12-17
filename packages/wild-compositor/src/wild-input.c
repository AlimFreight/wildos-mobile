/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Input the compositor keeps for itself before apps see it, as Android's
 * input dispatcher does for system gestures:
 *
 * - Edge swipes for Back. A touch that starts in the shell's edge zone over
 *   an app goes to the app at once (taps, long presses and vertical scrolls
 *   near the edge keep working). Once it moves inwards past the touch slop,
 *   before moving vertically as far, the app gets wl_touch.cancel and the
 *   rest of the swipe goes to the shell (wild_edge_swipe_v1). A mouse cannot
 *   be cancelled, so a press in the zone is held back until the motion
 *   decides, and replayed to the app if it was not a swipe.
 * - The screen off. With every output powered off no touch or pointer input
 *   reaches any client; double taps are reported to the shell for Tap to
 *   wake.
 * - Back itself, as a key press on the app window (send_back).
 */

#define G_LOG_DOMAIN "wild-input"

#include "phoc-config.h"

#include "cursor.h"
#include "desktop.h"
#include "output.h"
#include "seat.h"
#include "server.h"
#include "surface-control.h"
#include "view.h"
#include "wild-input.h"
#include "wild-zoom.h"

#include "wild-surface-control-v1-protocol.h"

#include <linux/input-event-codes.h>
#include <math.h>
#include <wlr/interfaces/wlr_keyboard.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xdg_shell.h>

/* Android's touch slop is 8 dp; a little more, as phone panels are noisy */
#define EDGE_SLOP 10.0
/* A held mouse press that has not become a swipe by then goes to the app */
#define EDGE_HOLD_MS 300

/* Android's double tap: 300 ms between taps, each a short touch close in place */
#define TAP_MAX_MS 300
#define TAP_MAX_MOVE 24.0
#define DOUBLE_TAP_MAX_MS 300
#define DOUBLE_TAP_MAX_DISTANCE 48.0

typedef enum {
  EDGE_NONE,
  EDGE_PENDING,
  EDGE_TAKEN,
} EdgeState;

static struct {
  EdgeState               state;
  guint                   edge;
  gboolean                is_touch;
  int32_t                 touch_id;
  double                  x0, y0;
  uint32_t                t0;
  struct wlr_surface     *surface;     /* the app surface the touch went to */
  struct wl_listener      surface_destroy;
  char                   *app_id;

  /* A mouse press held back while the motion decides */
  PhocCursor             *cursor;
  struct wlr_pointer_button_event held;
  gboolean                holding;
  struct wl_event_source *hold_timer;
} edge;

static struct {
  gboolean down;
  double   down_x, down_y;
  uint32_t down_t;
  gboolean have_tap;
  double   tap_x, tap_y;
  uint32_t tap_t;
  gboolean pointer_down_while_off;
  GHashTable *touch_ids;          /* touches that went down with the screen off */
} wake;


/**
 * wild_input_screen_off:
 *
 * Returns: %TRUE when every output is powered off
 */
gboolean
wild_input_screen_off (void)
{
  PhocDesktop *desktop = phoc_server_get_desktop (phoc_server_get_default ());
  PhocOutput *output;
  gboolean any = FALSE;

  wl_list_for_each (output, &desktop->outputs, link) {
    any = TRUE;
    if (output->wlr_output->enabled)
      return FALSE;
  }

  return any;
}

/* {{{ Double tap while off */

static void
wake_down (double x, double y, uint32_t t)
{
  wake.down = TRUE;
  wake.down_x = x;
  wake.down_y = y;
  wake.down_t = t;
}


static void
wake_up (double x, double y, uint32_t t)
{
  if (!wake.down)
    return;
  wake.down = FALSE;

  if (t - wake.down_t > TAP_MAX_MS || hypot (x - wake.down_x, y - wake.down_y) > TAP_MAX_MOVE) {
    wake.have_tap = FALSE;
    return;
  }

  if (wake.have_tap && wake.down_t - wake.tap_t <= DOUBLE_TAP_MAX_MS &&
      hypot (x - wake.tap_x, y - wake.tap_y) <= DOUBLE_TAP_MAX_DISTANCE) {
    wake.have_tap = FALSE;
    g_info ("double tap at %.0f,%.0f while the screen was off", x, y);
    phoc_surface_control_wake_double_tap (x, y);
    return;
  }

  wake.have_tap = TRUE;
  wake.tap_x = x;
  wake.tap_y = y;
  wake.tap_t = t;
}

/* }}} */

/* {{{ Edge swipes */

static void
edge_forget_surface (void)
{
  if (edge.surface) {
    wl_list_remove (&edge.surface_destroy.link);
    edge.surface = NULL;
  }
}


static void
handle_edge_surface_destroy (struct wl_listener *listener, void *data)
{
  edge_forget_surface ();
}


static void
edge_reset (void)
{
  edge_forget_surface ();
  g_clear_pointer (&edge.hold_timer, wl_event_source_remove);
  g_clear_pointer (&edge.app_id, g_free);
  edge.holding = FALSE;
  edge.state = EDGE_NONE;
}


/* Hands a held mouse press to the app after all */
static void
edge_release_hold (void)
{
  struct wlr_pointer_button_event held = edge.held;
  PhocCursor *cursor = edge.cursor;
  gboolean holding = edge.holding;

  edge.holding = FALSE;
  g_clear_pointer (&edge.hold_timer, wl_event_source_remove);
  if (holding && cursor)
    phoc_cursor_replay_button (cursor, &held);
}


static int
handle_hold_timeout (void *data)
{
  edge.hold_timer = NULL;
  if (edge.state == EDGE_PENDING && !edge.is_touch) {
    edge_release_hold ();
    edge_reset ();
  }
  return 0;
}


/**
 * wild_input_cancel_edge:
 *
 * Ends a swipe the shell was given without a decision, e.g. when it gives
 * up its edges.
 */
void
wild_input_cancel_edge (void)
{
  if (edge.state == EDGE_TAKEN)
    phoc_surface_control_edge_cancel ();
  else if (edge.state == EDGE_PENDING && !edge.is_touch)
    edge_release_hold ();
  edge_reset ();
}


/* Whether a press at lx, ly starts in a claimed edge zone over an app.
 *
 * While the shell moves a window, a new swipe is normally its gesture's,
 * not a Back. The exception is a lone finger with nothing under it: the
 * window the shell is settling after a Back takes no input, and a quick
 * second Back there was lost (Android takes both). It goes to the window in
 * focus, which is the one being settled. */
static guint
edge_at (PhocSeat *seat, gboolean lone_finger, double lx, double ly,
         struct wlr_surface **surface_out, PhocView **view_out)
{
  PhocDesktop *desktop = phoc_server_get_desktop (phoc_server_get_default ());
  PhocOutput *output;
  struct wlr_surface *surface;
  PhocView *view = NULL;
  struct wlr_box box;
  double left, right, sx, sy;
  guint which = 0;

  if (!phoc_surface_control_edge_widths (&left, &right))
    return 0;

  gboolean shell_moving = phoc_surface_control_any_active ();

  if (shell_moving && !lone_finger)
    return 0;

  output = phoc_desktop_layout_get_output (desktop, lx, ly);
  if (!output)
    return 0;
  wlr_output_layout_get_box (desktop->layout, output->wlr_output, &box);

  if (left > 0 && lx - box.x < left)
    which = WILD_EDGE_SWIPE_V1_EDGE_LEFT;
  else if (right > 0 && box.x + box.width - lx <= right)
    which = WILD_EDGE_SWIPE_V1_EDGE_RIGHT;
  else
    return 0;

  /* Shell surfaces (home, home bar, panels, lock) handle their own edges */
  surface = phoc_desktop_wlr_surface_at (desktop, lx, ly, &sx, &sy, &view);
  if (!surface && shell_moving) {
    view = phoc_seat_get_focus_view (seat);
    if (!view || !phoc_view_is_mapped (view))
      return 0;
    *surface_out = NULL;
    *view_out = view;
    return which;
  }
  if (!surface || !view || shell_moving)
    return 0;

  *surface_out = surface;
  *view_out = view;
  return which;
}


static void
edge_start (PhocCursor *cursor, gboolean is_touch, int32_t touch_id, double lx, double ly,
            uint32_t time, guint which, struct wlr_surface *surface, PhocView *view)
{
  edge_reset ();
  edge.state = EDGE_PENDING;
  edge.edge = which;
  edge.is_touch = is_touch;
  edge.touch_id = touch_id;
  edge.x0 = lx;
  edge.y0 = ly;
  edge.t0 = time;
  edge.cursor = cursor;
  edge.app_id = g_strdup (phoc_view_get_app_id (view) ?: "");
  edge.surface = surface;
  if (surface) {
    edge.surface_destroy.notify = handle_edge_surface_destroy;
    wl_signal_add (&surface->events.destroy, &edge.surface_destroy);
  }
}


/* Decides a pending swipe from the latest position. Returns TRUE if it was
 * just taken. */
static gboolean
edge_decide (struct wlr_touch *touch, double lx, double ly, uint32_t time)
{
  double inward = edge.edge == WILD_EDGE_SWIPE_V1_EDGE_LEFT ? lx - edge.x0 : edge.x0 - lx;
  double vertical = fabs (ly - edge.y0);

  if (inward >= EDGE_SLOP && inward > vertical) {
    if (edge.is_touch && edge.surface)
      phoc_cursor_cancel_touch (edge.cursor, edge.surface);
    if (edge.is_touch)
      phoc_cursor_end_touch_gestures (edge.cursor, touch, edge.touch_id, time);
    edge.holding = FALSE;
    g_clear_pointer (&edge.hold_timer, wl_event_source_remove);
    edge_forget_surface ();
    edge.state = EDGE_TAKEN;
    g_info ("edge swipe from the %s edge taken from %s",
            edge.edge == WILD_EDGE_SWIPE_V1_EDGE_LEFT ? "left" : "right", edge.app_id);
    phoc_surface_control_edge_begin (edge.edge, edge.t0, edge.x0, edge.y0, edge.app_id);
    phoc_surface_control_edge_motion (time, lx, ly);
    return TRUE;
  }

  if (vertical >= EDGE_SLOP || inward <= -EDGE_SLOP) {
    if (!edge.is_touch)
      edge_release_hold ();
    edge_reset ();
  }

  return FALSE;
}

/* }}} */

/* {{{ Magnification: two fingers move round the magnified screen */

#define PAN_MAX_TOUCHES 10

static struct {
  gboolean panning;
  int      ids[PAN_MAX_TOUCHES];
  double   x[PAN_MAX_TOUCHES], y[PAN_MAX_TOUCHES];
  int      count;
  double   cx, cy;
} pan;


/* Where a touch is on the glass in layout coordinates, before the
 * magnification maps it to what is drawn there. */
static void
pan_raw (PhocCursor *cursor, struct wlr_touch *touch, double ex, double ey, double *x, double *y)
{
  wlr_cursor_absolute_to_layout_coords (cursor->cursor, &touch->base, ex, ey, x, y);
}


static void
pan_centre (double *cx, double *cy)
{
  *cx = *cy = 0;
  for (int i = 0; i < pan.count; i++) {
    *cx += pan.x[i] / pan.count;
    *cy += pan.y[i] / pan.count;
  }
}


static int
pan_index (int id)
{
  for (int i = 0; i < pan.count; i++) {
    if (pan.ids[i] == id)
      return i;
  }
  return -1;
}


static gboolean
pan_down (PhocCursor *cursor, struct wlr_touch_down_event *event)
{
  if (pan.count < PAN_MAX_TOUCHES && pan_index (event->touch_id) < 0) {
    pan.ids[pan.count] = event->touch_id;
    pan_raw (cursor, event->touch, event->x, event->y, &pan.x[pan.count], &pan.y[pan.count]);
    pan.count++;
  }
  if (!pan.panning && wild_zoom_active () && pan.count == 2) {
    struct wlr_touch_point *first = wlr_seat_touch_get_point (cursor->seat->seat, pan.ids[0]);

    pan.panning = TRUE;
    pan_centre (&pan.cx, &pan.cy);
    /* The first finger went to the app; it is the compositor's now. */
    if (first && first->surface)
      phoc_cursor_cancel_touch (cursor, first->surface);
    phoc_cursor_end_touch_gestures (cursor, event->touch, pan.ids[0], event->time_msec);
  }
  return pan.panning;
}


static gboolean
pan_motion (PhocCursor *cursor, struct wlr_touch_motion_event *event)
{
  int i = pan_index (event->touch_id);
  double cx, cy;

  if (i < 0)
    return pan.panning;
  pan_raw (cursor, event->touch, event->x, event->y, &pan.x[i], &pan.y[i]);
  if (!pan.panning)
    return FALSE;
  pan_centre (&cx, &cy);
  wild_zoom_pan (cx - pan.cx, cy - pan.cy);
  pan.cx = cx;
  pan.cy = cy;
  return TRUE;
}


static gboolean
pan_up (struct wlr_touch_up_event *event)
{
  gboolean was = pan.panning;
  int i = pan_index (event->touch_id);

  if (i >= 0) {
    pan.ids[i] = pan.ids[pan.count - 1];
    pan.x[i] = pan.x[pan.count - 1];
    pan.y[i] = pan.y[pan.count - 1];
    pan.count--;
  }
  /* Panning lasts until every finger is off. */
  if (pan.count == 0)
    pan.panning = FALSE;
  else if (pan.panning)
    pan_centre (&pan.cx, &pan.cy);
  return was;
}

/* }}} */

gboolean
wild_input_touch_down (PhocCursor *cursor, struct wlr_touch_down_event *event, double lx, double ly)
{
  struct wlr_surface *surface = NULL;
  PhocView *view = NULL;
  guint which;

  if (wild_input_screen_off ()) {
    if (!wake.touch_ids)
      wake.touch_ids = g_hash_table_new (g_direct_hash, g_direct_equal);
    g_hash_table_add (wake.touch_ids, GINT_TO_POINTER (event->touch_id));
    /* Only a single finger can tap */
    if (g_hash_table_size (wake.touch_ids) == 1)
      wake_down (lx, ly, event->time_msec);
    else
      wake.down = FALSE;
    return TRUE;
  }

  if (pan_down (cursor, event))
    return TRUE;

  /* A second finger: not a back swipe */
  if (edge.state != EDGE_NONE) {
    wild_input_cancel_edge ();
    return FALSE;
  }

  which = edge_at (cursor->seat, g_hash_table_size (phoc_cursor_get_touch_points (cursor)) == 1,
                   lx, ly, &surface, &view);
  if (which)
    edge_start (cursor, TRUE, event->touch_id, lx, ly, event->time_msec, which, surface, view);

  return FALSE;
}


gboolean
wild_input_touch_motion (PhocCursor *cursor, struct wlr_touch_motion_event *event, double lx, double ly)
{
  if (wake.touch_ids && g_hash_table_contains (wake.touch_ids, GINT_TO_POINTER (event->touch_id)))
    return TRUE;

  if (pan_motion (cursor, event))
    return TRUE;

  if (edge.state == EDGE_NONE || !edge.is_touch || edge.touch_id != event->touch_id)
    return FALSE;

  if (edge.state == EDGE_PENDING)
    return edge_decide (event->touch, lx, ly, event->time_msec);

  phoc_surface_control_edge_motion (event->time_msec, lx, ly);
  return TRUE;
}


gboolean
wild_input_touch_up (PhocCursor *cursor, struct wlr_touch_up_event *event, double lx, double ly)
{
  if (wake.touch_ids && g_hash_table_remove (wake.touch_ids, GINT_TO_POINTER (event->touch_id))) {
    if (wild_input_screen_off ())
      wake_up (lx, ly, event->time_msec);
    return TRUE;
  }

  if (pan_up (event))
    return TRUE;

  if (edge.state == EDGE_NONE || !edge.is_touch || edge.touch_id != event->touch_id)
    return FALSE;

  if (edge.state == EDGE_TAKEN) {
    phoc_surface_control_edge_end (event->time_msec, lx, ly);
    edge_reset ();
    return TRUE;
  }

  edge_reset ();
  return FALSE;
}


gboolean
wild_input_pointer_button (PhocCursor *cursor, struct wlr_pointer_button_event *event)
{
  double lx = cursor->cursor->x, ly = cursor->cursor->y;
  gboolean pressed = event->state == WL_POINTER_BUTTON_STATE_PRESSED;
  struct wlr_surface *surface = NULL;
  PhocView *view = NULL;
  guint which;

  if (wild_input_screen_off () || (!pressed && wake.pointer_down_while_off)) {
    if (event->button == BTN_LEFT) {
      if (pressed) {
        wake.pointer_down_while_off = TRUE;
        wake_down (lx, ly, event->time_msec);
      } else {
        wake.pointer_down_while_off = FALSE;
        if (wild_input_screen_off ())
          wake_up (lx, ly, event->time_msec);
      }
    }
    return TRUE;
  }

  if (event->button != BTN_LEFT)
    return FALSE;

  if (pressed) {
    if (edge.state != EDGE_NONE)
      wild_input_cancel_edge ();

    which = edge_at (cursor->seat, FALSE, lx, ly, &surface, &view);
    if (!which)
      return FALSE;

    edge_start (cursor, FALSE, -1, lx, ly, event->time_msec, which, surface, view);
    edge.held = *event;
    edge.holding = TRUE;
    edge.hold_timer = wl_event_loop_add_timer (
      wl_display_get_event_loop (phoc_server_get_wl_display (phoc_server_get_default ())),
      handle_hold_timeout, NULL);
    wl_event_source_timer_update (edge.hold_timer, EDGE_HOLD_MS);
    return TRUE;
  }

  if (edge.state == EDGE_TAKEN && !edge.is_touch) {
    phoc_surface_control_edge_end (event->time_msec, lx, ly);
    edge_reset ();
    return TRUE;
  }

  if (edge.state == EDGE_PENDING && !edge.is_touch) {
    /* A click at the edge: the app gets the press it was owed, then this */
    edge_release_hold ();
    edge_reset ();
  }

  return FALSE;
}


void
wild_input_pointer_moved (PhocCursor *cursor, uint32_t time)
{
  double lx = cursor->cursor->x, ly = cursor->cursor->y;

  if (edge.state == EDGE_NONE || edge.is_touch)
    return;

  if (edge.state == EDGE_PENDING)
    edge_decide (NULL, lx, ly, time);
  else
    phoc_surface_control_edge_motion (time, lx, ly);
}

/* {{{ Back */

static gboolean
view_wants_escape (PhocView *view)
{
  struct wlr_xdg_surface *xdg;

  /* A dialog closes before the page behind it goes back */
  if (view->parent)
    return TRUE;

  xdg = view->wlr_surface ? wlr_xdg_surface_try_from_wlr_surface (view->wlr_surface) : NULL;
  return xdg && !wl_list_empty (&xdg->popups);
}


static void
press_key (struct wlr_seat *seat, uint32_t key)
{
  struct timespec now;
  uint32_t ms;

  clock_gettime (CLOCK_MONOTONIC, &now);
  ms = now.tv_sec * 1000 + now.tv_nsec / 1000000;
  wlr_seat_keyboard_notify_key (seat, ms, key, WL_KEYBOARD_KEY_STATE_PRESSED);
  wlr_seat_keyboard_notify_key (seat, ms, key, WL_KEYBOARD_KEY_STATE_RELEASED);
}


/* A keyboard for phones with no keymap of their own on the seat: Back and
 * Escape need a keymap that has them, and the default evdev one does. */
static struct wlr_keyboard *
fallback_keyboard (void)
{
  static const struct wlr_keyboard_impl impl = { .name = "wild-back-keyboard" };
  static struct wlr_keyboard keyboard;
  static gboolean ready;

  if (!ready) {
    struct xkb_context *context = xkb_context_new (XKB_CONTEXT_NO_FLAGS);
    struct xkb_keymap *keymap = xkb_keymap_new_from_names (context, NULL,
                                                           XKB_KEYMAP_COMPILE_NO_FLAGS);

    wlr_keyboard_init (&keyboard, &impl, "wild-back-keyboard");
    if (keymap)
      wlr_keyboard_set_keymap (&keyboard, keymap);
    xkb_keymap_unref (keymap);
    xkb_context_unref (context);
    ready = TRUE;
  }

  return &keyboard;
}


/**
 * wild_input_send_back:
 * @view: (nullable): The app window, or %NULL for the focused one
 * @escape: (out): Whether Escape was sent instead of XF86Back
 *
 * Returns: (nullable): The app id Back went to, %NULL if there was no app
 *   window to send it to
 */
const char *
wild_input_send_back (PhocView *view, gboolean *escape)
{
  PhocInput *input = phoc_server_get_input (phoc_server_get_default ());
  PhocSeat *seat = phoc_input_get_seats (input) ? phoc_input_get_seats (input)->data : NULL;
  struct wlr_seat *wlr_seat;
  struct wlr_surface *focused;
  uint32_t key;

  *escape = FALSE;
  if (!seat || wild_input_screen_off ())
    return NULL;
  wlr_seat = seat->seat;

  if (!view)
    view = phoc_seat_get_focus_view (seat);
  if (!view || !phoc_view_is_mapped (view))
    return NULL;

  if (phoc_seat_get_focus_view (seat) != view)
    phoc_seat_set_focus_view (seat, view);

  *escape = view_wants_escape (view);
  key = *escape ? KEY_ESC : KEY_BACK;

  if (!wlr_seat_get_keyboard (wlr_seat))
    wlr_seat_set_keyboard (wlr_seat, fallback_keyboard ());

  /* A shell surface can hold keyboard focus (seat->focused_layer); Back is
   * for the app, so it goes there and focus comes straight back. */
  focused = wlr_seat->keyboard_state.focused_surface;
  if (focused != view->wlr_surface) {
    struct wlr_keyboard *kb = wlr_seat_get_keyboard (wlr_seat);

    wlr_seat_keyboard_enter (wlr_seat, view->wlr_surface, NULL, 0, kb ? &kb->modifiers : NULL);
    press_key (wlr_seat, key);
    if (focused)
      wlr_seat_keyboard_enter (wlr_seat, focused, NULL, 0, kb ? &kb->modifiers : NULL);
  } else {
    press_key (wlr_seat, key);
  }

  g_info ("back sent to %s as %s", phoc_view_get_app_id (view) ?: "(no app id)",
          *escape ? "Escape" : "XF86Back");
  return phoc_view_get_app_id (view) ?: "";
}

/* }}} */
