/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The smallest shell-side user of wild-surface-control-v1's system
 * gestures, for checking them without the shell: claims both side edges,
 * prints every edge swipe event, sends Back when a swipe is released more
 * than --threshold units in from its edge, and prints double taps made
 * while the screen is off. It draws nothing (the shell draws the arrow).
 *
 *   wild-gesture-test [--width 24] [--threshold 64]
 */

#define _GNU_SOURCE

#include "wild-surface-control-v1-client-protocol.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wayland-client.h>

static struct wild_surface_control_manager_v1 *manager;
static double width = 24, threshold = 64;
static double start_x;
static int edge;


static void
edge_begin (void *data, struct wild_edge_swipe_v1 *swipe, uint32_t which, uint32_t time,
            wl_fixed_t x, wl_fixed_t y, const char *app_id)
{
  edge = which;
  start_x = wl_fixed_to_double (x);
  printf ("begin %s %.0f %.0f %s\n", which == WILD_EDGE_SWIPE_V1_EDGE_LEFT ? "left" : "right",
          start_x, wl_fixed_to_double (y), app_id);
}

static void
edge_motion (void *data, struct wild_edge_swipe_v1 *swipe, uint32_t time, wl_fixed_t x, wl_fixed_t y)
{
}

static void
edge_end (void *data, struct wild_edge_swipe_v1 *swipe, uint32_t time, wl_fixed_t x, wl_fixed_t y)
{
  double inward = fabs (wl_fixed_to_double (x) - start_x);

  printf ("end %.0f in from the edge\n", inward);
  if (inward >= threshold)
    wild_surface_control_manager_v1_send_back (manager, NULL);
}

static void
edge_cancel (void *data, struct wild_edge_swipe_v1 *swipe)
{
  printf ("cancel\n");
}

static const struct wild_edge_swipe_v1_listener edge_listener = {
  .begin = edge_begin,
  .motion = edge_motion,
  .end = edge_end,
  .cancel = edge_cancel,
};


static void
back_sent (void *data, struct wild_surface_control_manager_v1 *m, uint32_t key, const char *app_id)
{
  printf ("back %s %s\n", key == WILD_SURFACE_CONTROL_MANAGER_V1_BACK_KEY_ESCAPE ? "escape" : "back",
          *app_id ? app_id : "(none)");
}

static void
wake_double_tap (void *data, struct wild_surface_control_manager_v1 *m, wl_fixed_t x, wl_fixed_t y)
{
  printf ("double-tap %.0f %.0f\n", wl_fixed_to_double (x), wl_fixed_to_double (y));
}

static const struct wild_surface_control_manager_v1_listener manager_listener = {
  .back_sent = back_sent,
  .wake_double_tap = wake_double_tap,
};


static void
global (void *data, struct wl_registry *registry, uint32_t name, const char *interface,
        uint32_t version)
{
  if (strcmp (interface, wild_surface_control_manager_v1_interface.name) == 0 && version >= 2) {
    manager = wl_registry_bind (registry, name, &wild_surface_control_manager_v1_interface, 2);
    wild_surface_control_manager_v1_add_listener (manager, &manager_listener, NULL);
  }
}

static void global_remove (void *d, struct wl_registry *r, uint32_t n) {}

static const struct wl_registry_listener registry_listener = {
  .global = global,
  .global_remove = global_remove,
};


int
main (int argc, char **argv)
{
  for (int i = 1; i + 1 < argc; i += 2) {
    if (strcmp (argv[i], "--width") == 0)
      width = atof (argv[i + 1]);
    else if (strcmp (argv[i], "--threshold") == 0)
      threshold = atof (argv[i + 1]);
  }
  setvbuf (stdout, NULL, _IOLBF, 0);

  struct wl_display *display = wl_display_connect (NULL);
  if (!display)
    return 1;

  struct wl_registry *registry = wl_display_get_registry (display);
  wl_registry_add_listener (registry, &registry_listener, NULL);
  wl_display_roundtrip (display);
  if (!manager) {
    fprintf (stderr, "wild-gesture-test: no wild_surface_control_manager_v1 version 2\n");
    return 1;
  }

  struct wild_edge_swipe_v1 *swipe = wild_surface_control_manager_v1_get_edge_swipe (manager);
  wild_edge_swipe_v1_add_listener (swipe, &edge_listener, NULL);
  wild_edge_swipe_v1_set_widths (swipe, wl_fixed_from_double (width), wl_fixed_from_double (width));
  printf ("ready\n");

  while (wl_display_dispatch (display) != -1)
    ;
  return 0;
}
