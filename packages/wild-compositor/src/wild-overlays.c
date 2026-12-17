/*
 * Copyright (C) 2026 Wild OS contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#define G_LOG_DOMAIN "wild-overlays"

#include "phoc-config.h"
#include "cairo-texture.h"
#include "cursor.h"
#include "input.h"
#include "output.h"
#include "seat.h"
#include "server.h"
#include "touch-point.h"
#include "utils.h"
#include "wild-overlays.h"

#include <cairo.h>
#include <wlr/types/wlr_output_layout.h>

#define LABEL_W 320
#define LABEL_H 44

static PhocCairoTexture *pointer_label;
static PhocCairoTexture *rate_label;
static char pointer_text[64];
static char rate_text[32];
static gint64 frame_times[128];
static guint frame_count;


/* A label's text on a dark rounded box, redrawn only when it changes. */
static void
draw_label (PhocCairoTexture **label, char *shown, const char *text)
{
  cairo_t *cr;

  if (*label && g_strcmp0 (shown, text) == 0)
    return;
  g_strlcpy (shown, text, 64);
  if (!*label)
    *label = phoc_cairo_texture_new (LABEL_W, LABEL_H);
  cr = phoc_cairo_texture_get_context (*label);
  cairo_save (cr);
  cairo_set_operator (cr, CAIRO_OPERATOR_SOURCE);
  cairo_set_source_rgba (cr, 0, 0, 0, 0);
  cairo_paint (cr);
  cairo_set_source_rgba (cr, 0.05, 0.06, 0.08, 0.78);
  cairo_rectangle (cr, 0, 0, LABEL_W, LABEL_H);
  cairo_fill (cr);
  cairo_set_source_rgba (cr, 1, 1, 1, 1);
  cairo_select_font_face (cr, "monospace", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
  cairo_set_font_size (cr, 26);
  cairo_move_to (cr, 14, 31);
  cairo_show_text (cr, text);
  cairo_restore (cr);
  phoc_cairo_texture_update (*label);
}


static void
render_label (PhocRenderContext *ctx, PhocCairoTexture *label, int x, int y)
{
  struct wlr_box box = { .x = x, .y = y, .width = LABEL_W, .height = LABEL_H };
  struct wlr_texture *texture = phoc_cairo_texture_get_texture (label);

  if (!texture)
    return;
  phoc_output_transform_box (ctx->output, &box);
  wlr_render_pass_add_texture (ctx->render_pass, &(struct wlr_render_texture_options) {
      .texture = texture,
      .dst_box = box,
      .transform = ctx->output->wlr_output->transform,
    });
}


static void
render_cross (gpointer key, gpointer value, gpointer user_data)
{
  PhocTouchPoint *point = value;
  PhocRenderContext *ctx = user_data;
  PhocDesktop *desktop = phoc_server_get_desktop (phoc_server_get_default ());
  struct wlr_output *wlr_output = ctx->output->wlr_output;
  struct wlr_render_color colour = { 0.3, 0.8, 1.0, 0.9 };
  double ox = point->lx, oy = point->ly;
  int width, height;
  struct wlr_box h, v;
  char text[64];

  if (!wlr_output_layout_contains_point (desktop->layout, wlr_output, point->lx, point->ly))
    return;
  wlr_output_layout_output_coords (desktop->layout, wlr_output, &ox, &oy);
  wlr_output_effective_resolution (wlr_output, &width, &height);
  h = (struct wlr_box) { .x = 0, .y = oy - 1, .width = width, .height = 2 };
  v = (struct wlr_box) { .x = ox - 1, .y = 0, .width = 2, .height = height };
  phoc_utils_scale_box (&h, wlr_output->scale);
  phoc_utils_scale_box (&v, wlr_output->scale);
  phoc_output_transform_box (ctx->output, &h);
  phoc_output_transform_box (ctx->output, &v);
  wlr_render_pass_add_rect (ctx->render_pass, &(struct wlr_render_rect_options){ .box = h, .color = colour });
  wlr_render_pass_add_rect (ctx->render_pass, &(struct wlr_render_rect_options){ .box = v, .color = colour });

  g_snprintf (text, sizeof text, "X %.0f  Y %.0f", ox, oy);
  draw_label (&pointer_label, pointer_text, text);
}


void
wild_overlays_render (PhocRenderContext *ctx)
{
  PhocServer *server = phoc_server_get_default ();
  struct wlr_output *wlr_output = ctx->output->wlr_output;

  if (phoc_server_check_debug_flags (server, PHOC_SERVER_DEBUG_FLAG_POINTER_LOCATION)) {
    PhocInput *input = phoc_server_get_input (server);
    gboolean any = FALSE;

    for (GSList *l = phoc_input_get_seats (input); l; l = l->next) {
      GHashTable *points = phoc_cursor_get_touch_points (phoc_seat_get_cursor (PHOC_SEAT (l->data)));
      any = any || g_hash_table_size (points) > 0;
      g_hash_table_foreach (points, render_cross, ctx);
    }
    if (pointer_label && any)
      render_label (ctx, pointer_label, 0, wlr_output->height / 12);
  }

  if (phoc_server_check_debug_flags (server, PHOC_SERVER_DEBUG_FLAG_FRAME_RATE)) {
    gint64 now = g_get_monotonic_time ();
    guint fps = 0;
    char text[32];

    frame_times[frame_count++ % G_N_ELEMENTS (frame_times)] = now;
    for (guint i = 0; i < MIN (frame_count, G_N_ELEMENTS (frame_times)); i++) {
      if (now - frame_times[i] <= G_USEC_PER_SEC)
        fps++;
    }
    g_snprintf (text, sizeof text, "%u fps", fps);
    if (g_strcmp0 (text, rate_text) != 0) {
      struct wlr_box box = { .x = wlr_output->width - LABEL_W, .y = wlr_output->height / 12,
                             .width = LABEL_W, .height = LABEL_H };
      draw_label (&rate_label, rate_text, text);
      /* At most one more frame when the number changes, so the counter
       * never keeps the screen drawing by itself. */
      wlr_damage_ring_add_box (&ctx->output->damage_ring, &box);
    }
    render_label (ctx, rate_label, wlr_output->width - LABEL_W, wlr_output->height / 12);
  }
}


/* The cross spans the whole screen: a moving touch repaints it all. */
void
wild_overlays_touch_moved (void)
{
  PhocServer *server = phoc_server_get_default ();
  PhocDesktop *desktop = phoc_server_get_desktop (server);
  PhocOutput *output;

  if (!phoc_server_check_debug_flags (server, PHOC_SERVER_DEBUG_FLAG_POINTER_LOCATION))
    return;
  wl_list_for_each (output, &desktop->outputs, link) {
    wlr_damage_ring_add_whole (&output->damage_ring);
    wlr_output_schedule_frame (output->wlr_output);
  }
}
