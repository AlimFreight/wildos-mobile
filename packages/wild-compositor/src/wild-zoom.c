/*
 * Copyright (C) 2026 Wild OS contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#define G_LOG_DOMAIN "phoc-wild-zoom"

#include "phoc-config.h"

#include "wild-zoom.h"

#include "desktop.h"
#include "server.h"
#include "utils.h"

#include <wlr/types/wlr_output_layout.h>

/* The magnified part, in the first output's logical coordinates,
 * normalised: its centre, and the level. */
static struct {
  double   level;
  double   cx, cy;
  gboolean follow;
} zoom = { 1.0, 0.5, 0.5, TRUE };


static PhocOutput *
first_output (struct wlr_box *box)
{
  PhocDesktop *desktop = phoc_server_get_desktop (phoc_server_get_default ());
  PhocOutput *output;

  wl_list_for_each (output, &desktop->outputs, link) {
    wlr_output_layout_get_box (desktop->layout, output->wlr_output, box);
    if (box->width > 0 && box->height > 0)
      return output;
  }
  return NULL;
}


static void
damage_all (void)
{
  PhocDesktop *desktop = phoc_server_get_desktop (phoc_server_get_default ());
  PhocOutput *output;

  wl_list_for_each (output, &desktop->outputs, link)
    phoc_output_damage_whole (output);
}


static void
clamp_centre (void)
{
  double half = 0.5 / zoom.level;

  zoom.cx = CLAMP (zoom.cx, half, 1.0 - half);
  zoom.cy = CLAMP (zoom.cy, half, 1.0 - half);
}


void
wild_zoom_load (const char *path)
{
  g_autofree char *text = NULL;
  double level = 1.0;

  /* "LEVEL [follow|still]": still leaves it where it is while typing. */
  if (g_file_get_contents (path, &text, NULL, NULL)) {
    g_auto (GStrv) parts = g_strsplit (g_strstrip (text), " ", 2);

    level = g_ascii_strtod (parts[0], NULL);
    zoom.follow = !(parts[0] && parts[1] && g_str_has_prefix (parts[1], "still"));
  }
  level = CLAMP (level, 1.0, 8.0);
  if (G_APPROX_VALUE (level, zoom.level, 0.001))
    return;
  /* Coming on, it starts in the middle of the screen. */
  if (zoom.level <= 1.001) {
    zoom.cx = 0.5;
    zoom.cy = 0.5;
  }
  zoom.level = level;
  clamp_centre ();
  g_debug ("Magnification %.2f", zoom.level);
  damage_all ();
}


gboolean
wild_zoom_active (void)
{
  return zoom.level > 1.001;
}


void
wild_zoom_view (PhocOutput *output, float view[4])
{
  struct wlr_box logical, box;
  double s = 1.0 / zoom.level;
  int bw = output->wlr_output->width, bh = output->wlr_output->height;
  int lw, lh;

  if (!wild_zoom_active () || bw <= 0 || bh <= 0) {
    view[0] = view[1] = 0.0f;
    view[2] = view[3] = 1.0f;
    return;
  }
  wlr_output_effective_resolution (output->wlr_output, &lw, &lh);
  logical = (struct wlr_box) {
    .x = (zoom.cx - s / 2) * lw,
    .y = (zoom.cy - s / 2) * lh,
    .width = s * lw,
    .height = s * lh,
  };
  /* Into the buffer's pixels, with the output's scale and rotation. */
  box = logical;
  phoc_utils_scale_box (&box, output->wlr_output->scale);
  phoc_output_transform_box (output, &box);
  view[0] = (float) box.x / bw;
  view[1] = (float) box.y / bh;
  view[2] = (float) box.width / bw;
  view[3] = (float) box.height / bh;
}


void
wild_zoom_map (double *lx, double *ly)
{
  struct wlr_box box;
  double s = 1.0 / zoom.level, dx, dy;

  if (!wild_zoom_active () || !first_output (&box))
    return;
  dx = (*lx - box.x) / box.width;
  dy = (*ly - box.y) / box.height;
  *lx = box.x + (zoom.cx - s / 2 + dx * s) * box.width;
  *ly = box.y + (zoom.cy - s / 2 + dy * s) * box.height;
}


void
wild_zoom_pan (double dx, double dy)
{
  struct wlr_box box;

  if (!wild_zoom_active () || !first_output (&box))
    return;
  /* The finger drags the picture: what is under it stays under it. */
  zoom.cx -= dx / box.width / zoom.level;
  zoom.cy -= dy / box.height / zoom.level;
  clamp_centre ();
  damage_all ();
}


void
wild_zoom_follow (double lx, double ly)
{
  struct wlr_box box;
  double s, x, y;

  if (!wild_zoom_active () || !zoom.follow || !first_output (&box))
    return;
  s = 1.0 / zoom.level;
  x = (lx - box.x) / box.width;
  y = (ly - box.y) / box.height;
  /* Only once it leaves the part shown, with a margin of a tenth. */
  if (x > zoom.cx - s * 0.4 && x < zoom.cx + s * 0.4 && y > zoom.cy - s * 0.4 && y < zoom.cy + s * 0.4)
    return;
  zoom.cx = x;
  zoom.cy = y;
  clamp_centre ();
  damage_all ();
}
