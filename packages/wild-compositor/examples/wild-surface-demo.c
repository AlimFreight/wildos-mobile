/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Proves wild-surface-control-v1: a swipe up from the bottom edge shrinks
 * the live app window under the finger. Let go and it springs back, or
 * flies home if the swipe went far or fast enough; a moment later it opens
 * again out of the middle of the screen, like an app launch. A tap on the
 * edge shows recent apps: every open window as a live card, stacked above
 * the demo's own backdrop. Tap again to close it.
 *
 * Every frame the demo also draws its own outline around where it put the
 * window and applies the window's transaction in sync with that commit. If
 * the two ever drift apart by a frame the outline visibly lags the window.
 *
 * Without the protocol (stock Phoc) it falls back to what the shell does
 * today: it moves a card it draws itself. Both modes log presentation
 * feedback so frame pacing can be compared.
 *
 *   wild-surface-demo [--log FILE] [--fallback] [--edge PX] [--inset PX] [--fps N]
 *
 * --edge is the height of the strip that starts the swipe, --inset lifts it
 * clear of the shell's own home bar so both can run side by side.
 */

#define _GNU_SOURCE

#include "presentation-time-client-protocol.h"
#include "wild-surface-control-v1-client-protocol.h"
#include "wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>

#define HOME_PAUSE_MS 1200
#define CORNER_RADIUS 44.0
#define MIN_SCALE 0.18

typedef enum {
  IDLE,
  DRAGGING,
  SPRING_BACK,
  GOING_HOME,
  AT_HOME,
  OPENING,
  RECENTS,
} Phase;

typedef struct {
  struct zwlr_foreign_toplevel_handle_v1 *handle;
  struct wild_surface_control_v1         *control;
  int  gx, gy, gw, gh;
  bool have_geometry;
  bool activated, pending_activated;
  struct wl_list link;
} Toplevel;

typedef struct {
  struct wl_buffer *wl_buffer;
  void             *data;
  bool              busy;
} Buffer;

/* What the gesture puts on screen: the window's rectangle and look */
typedef struct {
  double x, y, w, h;
  double radius;
  double opacity;
} Frame;

static struct {
  struct wl_display    *display;
  struct wl_compositor *compositor;
  struct wl_shm        *shm;
  struct wl_seat       *seat;
  struct wl_pointer    *pointer;
  struct wl_touch      *touch;
  struct zwlr_layer_shell_v1 *layer_shell;
  struct zwlr_foreign_toplevel_manager_v1 *toplevel_manager;
  struct wild_surface_control_manager_v1 *control_manager;
  struct wp_presentation *presentation;

  struct wl_surface    *surface;
  struct zwlr_layer_surface_v1 *layer_surface;
  int width, height;
  int edge, inset;
  bool configured;
  Buffer buffers[2];

  struct wl_list toplevels;
  Toplevel *target;
  struct wild_surface_control_v1 *self_control;

  Phase phase;
  double start_x, start_y, x, y;
  double vel_y;                 /* px/ms, negative is up */
  double last_y_ms, last_y;
  double anim_t0_ms;
  Frame from, to, now;
  bool input_full;

  struct wl_callback *frame_cb;
  bool want_frame;
  struct wl_region *strip_region;

  struct { double x, y, w, h; bool on; } drawn_prev;
  FILE *log;
  bool fallback;
  unsigned frames;
  double fps;
  double last_commit_ms;
  bool frame_ready;
} demo;


static double
now_ms (void)
{
  struct timespec ts;

  clock_gettime (CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}


static void
log_event (const char *name)
{
  if (demo.log)
    fprintf (demo.log, "event %.3f %s\n", now_ms (), name);
}


static double
clamp (double v, double lo, double hi)
{
  return v < lo ? lo : (v > hi ? hi : v);
}

/* {{{ Drawing */

static void
buffer_release (void *data, struct wl_buffer *wl_buffer)
{
  Buffer *buffer = data;

  buffer->busy = false;
}

static const struct wl_buffer_listener buffer_listener = { .release = buffer_release };


static bool
create_buffers (void)
{
  int stride = demo.width * 4;
  size_t size = (size_t)stride * demo.height;
  int fd = memfd_create ("wild-surface-demo", MFD_CLOEXEC);

  if (fd < 0 || ftruncate (fd, size * 2) < 0)
    return false;

  void *data = mmap (NULL, size * 2, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (data == MAP_FAILED)
    return false;

  struct wl_shm_pool *pool = wl_shm_create_pool (demo.shm, fd, size * 2);
  for (int i = 0; i < 2; i++) {
    demo.buffers[i].wl_buffer = wl_shm_pool_create_buffer (pool, size * i, demo.width,
                                                           demo.height, stride,
                                                           WL_SHM_FORMAT_ARGB8888);
    demo.buffers[i].data = (char *)data + size * i;
    memset (demo.buffers[i].data, 0, size);
    wl_buffer_add_listener (demo.buffers[i].wl_buffer, &buffer_listener, &demo.buffers[i]);
  }
  wl_shm_pool_destroy (pool);
  close (fd);
  return true;
}


static bool
inside_rounded (double px, double py, const Frame *f)
{
  double r = f->radius;
  double cx = clamp (px, f->x + r, f->x + f->w - r);
  double cy = clamp (py, f->y + r, f->y + f->h - r);

  if (px < f->x || py < f->y || px >= f->x + f->w || py >= f->y + f->h)
    return false;
  return (px - cx) * (px - cx) + (py - cy) * (py - cy) <= r * r;
}


/* Premultiplied ARGB. In sync mode an outline traces the window's edge; in
 * fallback mode a solid card stands in for the window. */
static void
draw_frame (uint32_t *pixels, const Frame *f, bool on)
{
  memset (pixels, 0, (size_t)demo.width * demo.height * 4);
  if (!on)
    return;

  int x0 = clamp (floor (f->x) - 3, 0, demo.width);
  int x1 = clamp (ceil (f->x + f->w) + 3, 0, demo.width);
  int y0 = clamp (floor (f->y) - 3, 0, demo.height);
  int y1 = clamp (ceil (f->y + f->h) + 3, 0, demo.height);
  uint32_t a = (uint32_t)lround (255 * f->opacity);
  uint32_t card = (a << 24) | ((0x17 * a / 255) << 16) | ((0x18 * a / 255) << 8) | (0x1b * a / 255);
  uint32_t line = (a << 24) | ((0xff * a / 255) << 16) | ((0xb0 * a / 255) << 8) | (0x40 * a / 255);
  Frame outer = { f->x - 3, f->y - 3, f->w + 6, f->h + 6, f->radius + 3, 1 };

  for (int y = y0; y < y1; y++) {
    uint32_t *row = pixels + (size_t)y * demo.width;

    for (int x = x0; x < x1; x++) {
      double px = x + 0.5, py = y + 0.5;
      bool in = inside_rounded (px, py, f);

      if (demo.fallback) {
        if (in)
          row[x] = card;
      } else if (!in && inside_rounded (px, py, &outer)) {
        row[x] = line;
      }
    }
  }
}

/* }}} */

/* {{{ Gesture */

static Frame
identity_frame (void)
{
  Toplevel *t = demo.target;

  if (t && t->have_geometry)
    return (Frame) { t->gx, t->gy, t->gw, t->gh, 0, 1 };
  return (Frame) { 0, 0, demo.width, demo.height, 0, 1 };
}


/* The window follows the finger: its bottom edge stays under it, it shrinks
 * as it rises and slides sideways with the finger. */
static Frame
drag_frame (void)
{
  Frame id = identity_frame ();
  double dy = clamp (demo.start_y - demo.y, 0, demo.height);
  double p = clamp (dy / (demo.height * 0.6), 0, 1);
  double s = 1.0 - (1.0 - 0.42) * p;
  double w = id.w * s, h = id.h * s;
  double cx = id.x + id.w / 2 + (demo.x - demo.start_x);
  double bottom = id.y + id.h - dy;

  return (Frame) { cx - w / 2, bottom - h, w, h, CORNER_RADIUS * clamp (p * 4, 0, 1), 1 };
}


static Frame
home_frame (void)
{
  Frame id = identity_frame ();
  double w = id.w * MIN_SCALE, h = id.h * MIN_SCALE;

  return (Frame) { id.x + (id.w - w) / 2, id.y + id.h * 0.42 - h / 2, w, h, CORNER_RADIUS * 0.5, 0 };
}


static Frame
lerp_frame (const Frame *a, const Frame *b, double t)
{
  return (Frame) {
    a->x + (b->x - a->x) * t, a->y + (b->y - a->y) * t,
    a->w + (b->w - a->w) * t, a->h + (b->h - a->h) * t,
    a->radius + (b->radius - a->radius) * t,
    a->opacity + (b->opacity - a->opacity) * t,
  };
}


/* A critically damped spring from 0 to 1 that starts with the finger's
 * speed, so letting go never jerks. Returns progress, done once settled. */
static double
spring (double t_ms, double v0, bool *done)
{
  const double omega = 2 * M_PI / 380.0; /* response of about 380 ms */
  double t = t_ms;
  double x = 1.0 - (1.0 + (omega - v0) * t) * exp (-omega * t);

  *done = t_ms > 120 && fabs (1.0 - x) < 0.002;
  return *done ? 1.0 : x;
}


/* Opacity of a window going home: it stays solid until it is small */
static double
home_progress_opacity (double p)
{
  return 1.0 - clamp ((p - 0.55) / 0.45, 0, 1);
}

/* }}} */

/* {{{ Frames */

static void add_frame_callback (void);
static void kick (void);
static const struct wild_surface_control_v1_listener control_listener;


static void
presentation_sync_output (void *data, struct wp_presentation_feedback *fb,
                          struct wl_output *output)
{
}


static void
presentation_presented (void *data, struct wp_presentation_feedback *fb,
                        uint32_t tv_sec_hi, uint32_t tv_sec_lo, uint32_t tv_nsec,
                        uint32_t refresh, uint32_t seq_hi, uint32_t seq_lo, uint32_t flags)
{
  double committed = *(double *)data;
  double presented = (((uint64_t)tv_sec_hi << 32 | tv_sec_lo) * 1000.0) + tv_nsec / 1e6;

  if (demo.log)
    fprintf (demo.log, "present %.3f %.3f %u %u\n", committed, presented, refresh, flags);
  free (data);
  wp_presentation_feedback_destroy (fb);
}


static void
presentation_discarded (void *data, struct wp_presentation_feedback *fb)
{
  if (demo.log)
    fprintf (demo.log, "discarded %.3f\n", *(double *)data);
  free (data);
  wp_presentation_feedback_destroy (fb);
}

static const struct wp_presentation_feedback_listener feedback_listener = {
  .sync_output = presentation_sync_output,
  .presented = presentation_presented,
  .discarded = presentation_discarded,
};


static Buffer *
next_buffer (void)
{
  for (int i = 0; i < 2; i++) {
    if (!demo.buffers[i].busy)
      return &demo.buffers[i];
  }
  return NULL;
}


static void
set_input_full (bool full)
{
  if (full == demo.input_full)
    return;

  demo.input_full = full;
  wl_surface_set_input_region (demo.surface, full ? NULL : demo.strip_region);
}


/* Puts the window and the demo's own drawing on screen in the same frame */
static void
commit_frame (const Frame *f, bool on, bool more)
{
  Buffer *buffer = next_buffer ();
  Toplevel *t = demo.target;
  double scale;

  if (!buffer) {
    kick ();
    return;
  }

  draw_frame (buffer->data, f, on);

  if (!demo.fallback && t && t->control) {
    struct wild_surface_transaction_v1 *txn =
      wild_surface_control_manager_v1_create_transaction (demo.control_manager);
    Frame id = identity_frame ();

    if (!on || demo.phase == IDLE) {
      wild_surface_transaction_v1_reset (txn, t->control);
    } else if (demo.phase == AT_HOME) {
      wild_surface_transaction_v1_set_visible (txn, t->control, 0);
    } else {
      scale = f->w / id.w;
      wild_surface_transaction_v1_set_visible (txn, t->control, 1);
      wild_surface_transaction_v1_set_position (txn, t->control,
                                                wl_fixed_from_double (f->x),
                                                wl_fixed_from_double (f->y));
      wild_surface_transaction_v1_set_scale (txn, t->control, wl_fixed_from_double (scale));
      wild_surface_transaction_v1_set_corner_radius (txn, t->control,
                                                     wl_fixed_from_double (f->radius));
      wild_surface_transaction_v1_set_opacity (txn, t->control,
                                               wl_fixed_from_double (clamp (f->opacity, 0, 1)));
    }
    wild_surface_transaction_v1_apply (txn, demo.surface);
  }

  wl_surface_attach (demo.surface, buffer->wl_buffer, 0, 0);

  /* Only what changed: where the outline or card was and where it is now */
  if (demo.drawn_prev.on)
    wl_surface_damage_buffer (demo.surface, floor (demo.drawn_prev.x) - 4,
                              floor (demo.drawn_prev.y) - 4,
                              ceil (demo.drawn_prev.w) + 8, ceil (demo.drawn_prev.h) + 8);
  if (on)
    wl_surface_damage_buffer (demo.surface, floor (f->x) - 4, floor (f->y) - 4,
                              ceil (f->w) + 8, ceil (f->h) + 8);
  demo.drawn_prev.x = f->x;
  demo.drawn_prev.y = f->y;
  demo.drawn_prev.w = f->w;
  demo.drawn_prev.h = f->h;
  demo.drawn_prev.on = on;

  if (demo.presentation) {
    double *stamp = malloc (sizeof (double));

    *stamp = now_ms ();
    wp_presentation_feedback_add_listener (wp_presentation_feedback (demo.presentation,
                                                                     demo.surface),
                                           &feedback_listener, stamp);
  }

  if (more)
    add_frame_callback ();

  buffer->busy = true;
  demo.frames++;
  demo.last_commit_ms = now_ms ();
  wl_surface_commit (demo.surface);
}


static void
step (void)
{
  double t = now_ms () - demo.anim_t0_ms;
  bool done = false;
  double p;

  switch (demo.phase) {
  case DRAGGING:
    demo.now = drag_frame ();
    commit_frame (&demo.now, true, true);
    break;

  case SPRING_BACK:
    p = spring (t, 0, &done);
    demo.now = lerp_frame (&demo.from, &demo.to, p);
    if (done) {
      demo.phase = IDLE;
      set_input_full (false);
      commit_frame (&demo.now, false, false);
      fprintf (stderr, "wild-surface-demo: sprang back\n");
      log_event ("sprang-back");
    } else {
      commit_frame (&demo.now, true, true);
    }
    break;

  case GOING_HOME: {
    /* Fold the finger's upward speed into the spring (in progress per ms) */
    double dist = fabs (demo.to.y - demo.from.y) + 1;
    double v0 = clamp (-demo.vel_y / dist, 0, 0.02);

    p = spring (t, v0, &done);
    demo.now = lerp_frame (&demo.from, &demo.to, p);
    demo.now.opacity = home_progress_opacity (p);
    if (done) {
      demo.phase = AT_HOME;
      demo.anim_t0_ms = now_ms ();
      set_input_full (false);
      commit_frame (&demo.now, true, false);
      fprintf (stderr, "wild-surface-demo: home\n");
      log_event ("home");
    } else {
      commit_frame (&demo.now, true, true);
    }
    break;
  }

  case OPENING:
    p = spring (t, 0, &done);
    demo.now = lerp_frame (&demo.from, &demo.to, p);
    demo.now.opacity = clamp (p * 3, 0, 1);
    if (done) {
      demo.phase = IDLE;
      commit_frame (&demo.now, false, false);
      fprintf (stderr, "wild-surface-demo: opened\n");
      log_event ("opened");
    } else {
      commit_frame (&demo.now, true, true);
    }
    break;

  case AT_HOME:
  case IDLE:
  default:
    break;
  }
}


/* With --fps the demo holds each frame back to a fixed rate. The VM's
 * virtual display completes page flips at once, so without it the
 * compositor paces nothing and both compositors would be measured at
 * whatever rate the CPU allows instead of a phone's 60 Hz. */
static void
frame_done (void *data, struct wl_callback *cb, uint32_t time)
{
  wl_callback_destroy (cb);
  demo.frame_cb = NULL;

  if (demo.fps > 0 && now_ms () - demo.last_commit_ms < 1000.0 / demo.fps) {
    demo.frame_ready = true;
    return;
  }
  step ();
}

static const struct wl_callback_listener frame_listener = { .done = frame_done };


static void
add_frame_callback (void)
{
  if (demo.frame_cb)
    return;

  demo.frame_cb = wl_surface_frame (demo.surface);
  wl_callback_add_listener (demo.frame_cb, &frame_listener, NULL);
}


/* Starts the frame loop when nothing else is about to commit */
static void
kick (void)
{
  add_frame_callback ();
  wl_surface_commit (demo.surface);
}

/* }}} */

/* {{{ Input */

static Toplevel *
find_active_toplevel (void)
{
  Toplevel *t;

  wl_list_for_each (t, &demo.toplevels, link) {
    if (t->activated)
      return t;
  }
  return NULL;
}


static void
ensure_control (Toplevel *t)
{
  if (t->control || !demo.control_manager || demo.fallback)
    return;

  t->control = wild_surface_control_manager_v1_get_toplevel_control (demo.control_manager,
                                                                     t->handle);
  wild_surface_control_v1_add_listener (t->control, &control_listener, t);
}


/* Draws the whole buffer one premultiplied colour and commits it with the
 * transaction, so background and cards appear in the same frame. */
static void
commit_backdrop (struct wild_surface_transaction_v1 *txn, uint32_t argb)
{
  Buffer *buffer = next_buffer ();
  uint32_t *px;

  if (!buffer)
    buffer = &demo.buffers[0];
  px = buffer->data;
  for (int i = 0; i < demo.width * demo.height; i++)
    px[i] = argb;

  wild_surface_transaction_v1_apply (txn, demo.surface);
  wl_surface_attach (demo.surface, buffer->wl_buffer, 0, 0);
  wl_surface_damage_buffer (demo.surface, 0, 0, demo.width, demo.height);
  buffer->busy = true;
  demo.drawn_prev.on = false;
  wl_surface_commit (demo.surface);
}


/* Recent apps the way the shell would draw them: every open window as a
 * live card over the demo's own backdrop, no screenshots involved. */
static void
show_recents (void)
{
  struct wild_surface_transaction_v1 *txn;
  Toplevel *t;
  int n = 0, i = 0;
  double gap = 16, cw, x;

  wl_list_for_each (t, &demo.toplevels, link) {
    ensure_control (t);
    n++;
  }
  if (!demo.self_control)
    demo.self_control = wild_surface_control_manager_v1_get_layer_control (demo.control_manager,
                                                                           demo.surface);
  wl_display_roundtrip (demo.display);
  if (n == 0)
    return;

  cw = fmin (demo.width * 0.62, (demo.width - gap * (n + 1)) / n);
  x = (demo.width - (n * cw + (n - 1) * gap)) / 2;

  txn = wild_surface_control_manager_v1_create_transaction (demo.control_manager);
  wl_list_for_each_reverse (t, &demo.toplevels, link) {
    double s, ch;

    if (!t->control || !t->have_geometry)
      continue;
    s = cw / t->gw;
    ch = t->gh * s;
    wild_surface_transaction_v1_set_crop (txn, t->control, 0, 0,
                                          wl_fixed_from_int (t->gw), wl_fixed_from_int (t->gh));
    wild_surface_transaction_v1_set_position (txn, t->control,
                                              wl_fixed_from_double (x + i * (cw + gap)),
                                              wl_fixed_from_double ((demo.height - ch) / 2));
    wild_surface_transaction_v1_set_scale (txn, t->control, wl_fixed_from_double (s));
    wild_surface_transaction_v1_set_corner_radius (txn, t->control, wl_fixed_from_int (20));
    wild_surface_transaction_v1_set_visible (txn, t->control, 1);
    wild_surface_transaction_v1_place_above (txn, t->control, demo.self_control);
    i++;
  }

  demo.phase = RECENTS;
  set_input_full (true);
  commit_backdrop (txn, 0xeb0a0b0e);
  log_event ("recents");
  fprintf (stderr, "wild-surface-demo: recents with %d live windows\n", i);
}


static void
hide_recents (void)
{
  struct wild_surface_transaction_v1 *txn;
  Toplevel *t;

  txn = wild_surface_control_manager_v1_create_transaction (demo.control_manager);
  wl_list_for_each (t, &demo.toplevels, link) {
    if (t->control)
      wild_surface_transaction_v1_reset (txn, t->control);
  }

  demo.phase = IDLE;
  set_input_full (false);
  commit_backdrop (txn, 0);
  log_event ("recents-closed");
  fprintf (stderr, "wild-surface-demo: recents closed\n");
}


static void
press (double x, double y)
{
  if (demo.phase == RECENTS) {
    hide_recents ();
    return;
  }

  if (demo.phase != IDLE || y < demo.height - demo.inset - demo.edge ||
      y >= demo.height - demo.inset)
    return;

  demo.target = find_active_toplevel ();
  if (!demo.target && !demo.fallback) {
    fprintf (stderr, "wild-surface-demo: no app window to move\n");
    return;
  }
  if (demo.target && !demo.target->control && demo.control_manager && !demo.fallback) {
    demo.target->control =
      wild_surface_control_manager_v1_get_toplevel_control (demo.control_manager,
                                                            demo.target->handle);
    wild_surface_control_v1_add_listener (demo.target->control, &control_listener, demo.target);
    wl_display_roundtrip (demo.display);
  }

  demo.phase = DRAGGING;
  log_event ("press");
  demo.start_x = demo.x = x;
  demo.start_y = demo.y = y;
  demo.vel_y = 0;
  demo.last_y = y;
  demo.last_y_ms = now_ms ();
  set_input_full (true);
  kick ();
}


static void
motion (double x, double y)
{
  double t = now_ms ();

  if (demo.phase != DRAGGING)
    return;

  if (t - demo.last_y_ms > 0.5) {
    double v = (y - demo.last_y) / (t - demo.last_y_ms);

    /* Smoothed, so one late event does not decide the gesture */
    demo.vel_y = demo.vel_y * 0.6 + v * 0.4;
    demo.last_y = y;
    demo.last_y_ms = t;
  }
  demo.x = x;
  demo.y = y;
}


static void
release (void)
{
  double dy;

  if (demo.phase != DRAGGING)
    return;

  dy = demo.start_y - demo.y;
  demo.from = drag_frame ();
  demo.anim_t0_ms = now_ms ();

  /* A tap on the edge, not a swipe: show recent apps */
  if (fabs (dy) < 6 && fabs (demo.x - demo.start_x) < 6 && !demo.fallback) {
    struct wild_surface_transaction_v1 *txn =
      wild_surface_control_manager_v1_create_transaction (demo.control_manager);

    if (demo.target && demo.target->control)
      wild_surface_transaction_v1_reset (txn, demo.target->control);
    wild_surface_transaction_v1_apply (txn, NULL);
    demo.phase = IDLE;
    show_recents ();
    return;
  }

  if (dy > demo.height * 0.25 || (demo.vel_y < -0.6 && dy > 40)) {
    demo.phase = GOING_HOME;
    demo.to = home_frame ();
  } else {
    demo.phase = SPRING_BACK;
    demo.to = identity_frame ();
  }
  fprintf (stderr, "wild-surface-demo: release dy=%.0f v=%.2f px/ms -> %s\n", dy, demo.vel_y,
           demo.phase == GOING_HOME ? "home" : "back");
  log_event ("release");
  if (!demo.frame_cb)
    kick ();
}


static void
pointer_enter (void *data, struct wl_pointer *p, uint32_t serial, struct wl_surface *s,
               wl_fixed_t x, wl_fixed_t y)
{
  demo.x = wl_fixed_to_double (x);
  demo.y = wl_fixed_to_double (y);
}

static void
pointer_leave (void *data, struct wl_pointer *p, uint32_t serial, struct wl_surface *s)
{
  release ();
}

static void
pointer_motion (void *data, struct wl_pointer *p, uint32_t time, wl_fixed_t x, wl_fixed_t y)
{
  if (demo.phase == DRAGGING)
    motion (wl_fixed_to_double (x), wl_fixed_to_double (y));
  else {
    demo.x = wl_fixed_to_double (x);
    demo.y = wl_fixed_to_double (y);
  }
}

static void
pointer_button (void *data, struct wl_pointer *p, uint32_t serial, uint32_t time,
                uint32_t button, uint32_t state)
{
  if (button != BTN_LEFT)
    return;
  if (state == WL_POINTER_BUTTON_STATE_PRESSED)
    press (demo.x, demo.y);
  else
    release ();
}

static void pointer_axis (void *d, struct wl_pointer *p, uint32_t t, uint32_t a, wl_fixed_t v) {}
static void pointer_frame (void *d, struct wl_pointer *p) {}
static void pointer_axis_source (void *d, struct wl_pointer *p, uint32_t s) {}
static void pointer_axis_stop (void *d, struct wl_pointer *p, uint32_t t, uint32_t a) {}
static void pointer_axis_discrete (void *d, struct wl_pointer *p, uint32_t a, int32_t v) {}

static const struct wl_pointer_listener pointer_listener = {
  .enter = pointer_enter,
  .leave = pointer_leave,
  .motion = pointer_motion,
  .button = pointer_button,
  .axis = pointer_axis,
  .frame = pointer_frame,
  .axis_source = pointer_axis_source,
  .axis_stop = pointer_axis_stop,
  .axis_discrete = pointer_axis_discrete,
};


static void
touch_down (void *data, struct wl_touch *t, uint32_t serial, uint32_t time,
            struct wl_surface *s, int32_t id, wl_fixed_t x, wl_fixed_t y)
{
  if (id == 0)
    press (wl_fixed_to_double (x), wl_fixed_to_double (y));
}

static void
touch_up (void *data, struct wl_touch *t, uint32_t serial, uint32_t time, int32_t id)
{
  if (id == 0)
    release ();
}

static void
touch_motion (void *data, struct wl_touch *t, uint32_t time, int32_t id,
              wl_fixed_t x, wl_fixed_t y)
{
  if (id == 0)
    motion (wl_fixed_to_double (x), wl_fixed_to_double (y));
}

static void touch_frame (void *d, struct wl_touch *t) {}
static void touch_cancel (void *d, struct wl_touch *t) { release (); }

static const struct wl_touch_listener touch_listener = {
  .down = touch_down,
  .up = touch_up,
  .motion = touch_motion,
  .frame = touch_frame,
  .cancel = touch_cancel,
};


static void
seat_capabilities (void *data, struct wl_seat *seat, uint32_t caps)
{
  if ((caps & WL_SEAT_CAPABILITY_POINTER) && !demo.pointer) {
    demo.pointer = wl_seat_get_pointer (seat);
    wl_pointer_add_listener (demo.pointer, &pointer_listener, NULL);
  }
  if ((caps & WL_SEAT_CAPABILITY_TOUCH) && !demo.touch) {
    demo.touch = wl_seat_get_touch (seat);
    wl_touch_add_listener (demo.touch, &touch_listener, NULL);
  }
}

static void seat_name (void *data, struct wl_seat *seat, const char *name) {}

static const struct wl_seat_listener seat_listener = {
  .capabilities = seat_capabilities,
  .name = seat_name,
};

/* }}} */

/* {{{ Toplevels */

static void
control_geometry (void *data, struct wild_surface_control_v1 *control,
                  int32_t x, int32_t y, int32_t w, int32_t h)
{
  Toplevel *t = data;

  t->gx = x;
  t->gy = y;
  t->gw = w;
  t->gh = h;
  t->have_geometry = true;
}

static void
control_closed (void *data, struct wild_surface_control_v1 *control)
{
  Toplevel *t = data;

  wild_surface_control_v1_destroy (t->control);
  t->control = NULL;
}

static const struct wild_surface_control_v1_listener control_listener = {
  .geometry = control_geometry,
  .closed = control_closed,
};


static void tl_title (void *d, struct zwlr_foreign_toplevel_handle_v1 *h, const char *s) {}
static void tl_app_id (void *d, struct zwlr_foreign_toplevel_handle_v1 *h, const char *s) {}
static void tl_output_enter (void *d, struct zwlr_foreign_toplevel_handle_v1 *h, struct wl_output *o) {}
static void tl_output_leave (void *d, struct zwlr_foreign_toplevel_handle_v1 *h, struct wl_output *o) {}
static void tl_parent (void *d, struct zwlr_foreign_toplevel_handle_v1 *h,
                       struct zwlr_foreign_toplevel_handle_v1 *p) {}

static void
tl_state (void *data, struct zwlr_foreign_toplevel_handle_v1 *h, struct wl_array *state)
{
  Toplevel *t = data;
  uint32_t *s;

  t->pending_activated = false;
  wl_array_for_each (s, state) {
    if (*s == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED)
      t->pending_activated = true;
  }
}

static void
tl_done (void *data, struct zwlr_foreign_toplevel_handle_v1 *h)
{
  Toplevel *t = data;

  t->activated = t->pending_activated;
}

static void
tl_closed (void *data, struct zwlr_foreign_toplevel_handle_v1 *h)
{
  Toplevel *t = data;

  if (demo.target == t) {
    demo.target = NULL;
    demo.phase = IDLE;
    set_input_full (false);
  }
  if (t->control)
    wild_surface_control_v1_destroy (t->control);
  zwlr_foreign_toplevel_handle_v1_destroy (t->handle);
  wl_list_remove (&t->link);
  free (t);
}

static const struct zwlr_foreign_toplevel_handle_v1_listener toplevel_listener = {
  .title = tl_title,
  .app_id = tl_app_id,
  .output_enter = tl_output_enter,
  .output_leave = tl_output_leave,
  .state = tl_state,
  .done = tl_done,
  .closed = tl_closed,
  .parent = tl_parent,
};


static void
manager_toplevel (void *data, struct zwlr_foreign_toplevel_manager_v1 *m,
                  struct zwlr_foreign_toplevel_handle_v1 *handle)
{
  Toplevel *t = calloc (1, sizeof (Toplevel));

  t->handle = handle;
  wl_list_insert (&demo.toplevels, &t->link);
  zwlr_foreign_toplevel_handle_v1_add_listener (handle, &toplevel_listener, t);
}

static void manager_finished (void *d, struct zwlr_foreign_toplevel_manager_v1 *m) {}

static const struct zwlr_foreign_toplevel_manager_v1_listener manager_listener = {
  .toplevel = manager_toplevel,
  .finished = manager_finished,
};

/* }}} */

static void
layer_configure (void *data, struct zwlr_layer_surface_v1 *surface, uint32_t serial,
                 uint32_t w, uint32_t h)
{
  zwlr_layer_surface_v1_ack_configure (surface, serial);
  if (demo.configured)
    return;

  demo.width = w;
  demo.height = h;
  demo.configured = true;
  if (!create_buffers ()) {
    fprintf (stderr, "wild-surface-demo: no buffers\n");
    exit (1);
  }

  demo.strip_region = wl_compositor_create_region (demo.compositor);
  wl_region_add (demo.strip_region, 0, h - demo.inset - demo.edge, w, demo.edge);
  wl_surface_set_input_region (demo.surface, demo.strip_region);
  wl_surface_attach (demo.surface, demo.buffers[0].wl_buffer, 0, 0);
  wl_surface_damage_buffer (demo.surface, 0, 0, w, h);
  demo.buffers[0].busy = true;
  wl_surface_commit (demo.surface);
}

static void
layer_closed (void *data, struct zwlr_layer_surface_v1 *surface)
{
  exit (0);
}

static const struct zwlr_layer_surface_v1_listener layer_listener = {
  .configure = layer_configure,
  .closed = layer_closed,
};


/* Fires after the window has sat at home for a moment, to open it again */
static void
leave_home (void)
{
  Frame id = identity_frame ();

  demo.from = home_frame ();
  demo.to = id;
  demo.phase = OPENING;
  log_event ("open");
  demo.anim_t0_ms = now_ms ();
  kick ();
}


static void
registry_global (void *data, struct wl_registry *registry, uint32_t name,
                 const char *interface, uint32_t version)
{
  if (strcmp (interface, wl_compositor_interface.name) == 0)
    demo.compositor = wl_registry_bind (registry, name, &wl_compositor_interface, 4);
  else if (strcmp (interface, wl_shm_interface.name) == 0)
    demo.shm = wl_registry_bind (registry, name, &wl_shm_interface, 1);
  else if (strcmp (interface, wl_seat_interface.name) == 0 && !demo.seat) {
    demo.seat = wl_registry_bind (registry, name, &wl_seat_interface, 5);
    wl_seat_add_listener (demo.seat, &seat_listener, NULL);
  } else if (strcmp (interface, zwlr_layer_shell_v1_interface.name) == 0)
    demo.layer_shell = wl_registry_bind (registry, name, &zwlr_layer_shell_v1_interface, 2);
  else if (strcmp (interface, zwlr_foreign_toplevel_manager_v1_interface.name) == 0) {
    demo.toplevel_manager = wl_registry_bind (registry, name,
                                              &zwlr_foreign_toplevel_manager_v1_interface, 3);
    zwlr_foreign_toplevel_manager_v1_add_listener (demo.toplevel_manager, &manager_listener, NULL);
  } else if (strcmp (interface, wild_surface_control_manager_v1_interface.name) == 0)
    demo.control_manager = wl_registry_bind (registry, name,
                                             &wild_surface_control_manager_v1_interface, 1);
  else if (strcmp (interface, wp_presentation_interface.name) == 0)
    demo.presentation = wl_registry_bind (registry, name, &wp_presentation_interface, 1);
}

static void registry_global_remove (void *d, struct wl_registry *r, uint32_t name) {}

static const struct wl_registry_listener registry_listener = {
  .global = registry_global,
  .global_remove = registry_global_remove,
};


int
main (int argc, char **argv)
{
  wl_list_init (&demo.toplevels);
  demo.edge = 28;

  for (int i = 1; i < argc; i++) {
    if (strcmp (argv[i], "--log") == 0 && i + 1 < argc)
      demo.log = fopen (argv[++i], "w");
    else if (strcmp (argv[i], "--fallback") == 0)
      demo.fallback = true;
    else if (strcmp (argv[i], "--edge") == 0 && i + 1 < argc)
      demo.edge = atoi (argv[++i]);
    else if (strcmp (argv[i], "--fps") == 0 && i + 1 < argc)
      demo.fps = atof (argv[++i]);
    else if (strcmp (argv[i], "--inset") == 0 && i + 1 < argc)
      demo.inset = atoi (argv[++i]);
    else {
      fprintf (stderr, "usage: %s [--log FILE] [--fallback] [--edge PX] [--inset PX] [--fps N]\n", argv[0]);
      return 2;
    }
  }
  if (demo.log)
    setvbuf (demo.log, NULL, _IOLBF, 0);

  demo.display = wl_display_connect (NULL);
  if (!demo.display) {
    fprintf (stderr, "wild-surface-demo: no Wayland display\n");
    return 1;
  }

  struct wl_registry *registry = wl_display_get_registry (demo.display);
  wl_registry_add_listener (registry, &registry_listener, NULL);
  wl_display_roundtrip (demo.display);
  wl_display_roundtrip (demo.display);

  if (!demo.compositor || !demo.shm || !demo.layer_shell) {
    fprintf (stderr, "wild-surface-demo: compositor lacks layer shell\n");
    return 1;
  }
  if (!demo.control_manager && !demo.fallback) {
    fprintf (stderr, "wild-surface-demo: no wild_surface_control_manager_v1, "
             "drawing a stand-in card instead\n");
    demo.fallback = true;
  }
  fprintf (stderr, "wild-surface-demo: %s mode\n", demo.fallback ? "fallback" : "live window");

  demo.surface = wl_compositor_create_surface (demo.compositor);
  demo.layer_surface = zwlr_layer_shell_v1_get_layer_surface (demo.layer_shell, demo.surface, NULL,
                                                              ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,
                                                              "wild-surface-demo");
  zwlr_layer_surface_v1_set_anchor (demo.layer_surface,
                                    ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
                                    ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
                                    ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
                                    ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
  zwlr_layer_surface_v1_set_exclusive_zone (demo.layer_surface, -1);
  zwlr_layer_surface_v1_add_listener (demo.layer_surface, &layer_listener, NULL);
  wl_surface_commit (demo.surface);

  struct pollfd pfd = { .fd = wl_display_get_fd (demo.display), .events = POLLIN };

  for (;;) {
    int timeout = -1;

    while (wl_display_prepare_read (demo.display) != 0)
      wl_display_dispatch_pending (demo.display);
    wl_display_flush (demo.display);

    if (demo.phase == AT_HOME) {
      timeout = HOME_PAUSE_MS - (int)(now_ms () - demo.anim_t0_ms);
      if (timeout < 0)
        timeout = 0;
    }
    if (demo.frame_ready) {
      int wait = (int)ceil (demo.last_commit_ms + 1000.0 / demo.fps - now_ms ());

      if (wait < 0)
        wait = 0;
      if (timeout < 0 || wait < timeout)
        timeout = wait;
    }

    int n = poll (&pfd, 1, timeout);
    if (n < 0 && errno != EINTR) {
      wl_display_cancel_read (demo.display);
      break;
    }
    if (n > 0) {
      if (wl_display_read_events (demo.display) < 0)
        break;
    } else {
      wl_display_cancel_read (demo.display);
    }
    wl_display_dispatch_pending (demo.display);

    if (demo.frame_ready && now_ms () - demo.last_commit_ms >= 1000.0 / demo.fps - 0.5) {
      demo.frame_ready = false;
      step ();
    }

    if (demo.phase == AT_HOME && now_ms () - demo.anim_t0_ms >= HOME_PAUSE_MS)
      leave_home ();
  }

  return 0;
}
