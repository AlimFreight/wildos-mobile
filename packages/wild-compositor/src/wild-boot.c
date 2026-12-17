/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The hand-over from the boot splash to the shell (wild-shell's
 * wild-boot-handover, docs/architecture.md "Boot and unlock"). Plymouth
 * only lets go of the display, so its last frame stays on the panel until
 * the first modeset here. Left to wlroots, that modeset shows black, and the
 * outputs stay black until the shell has started and drawn, a second or
 * more on a phone.
 *
 * Instead the very first commit carries a frame drawn here: black with the
 * picture Plymouth's loading phase settles on (wildos-mobile-branding
 * renders it as WILD_COMPOSITOR_BOOT_IMAGE_DIR/handover-WIDTH.png, for the
 * output's width in pixels, top aligned). Nothing else is drawn until the
 * shell's start-up window ("wild-boot", BootFinish.qml) maps, which starts
 * from the same picture, so surfaces that map before it never flash up.
 */

#define G_LOG_DOMAIN "phoc-wild-boot"

#include "phoc-config.h"

#include "wild-boot.h"

#include "desktop.h"
#include "render.h"
#include "render-private.h"
#include "server.h"

#include <cairo.h>
#include <drm_fourcc.h>
#include <wlr/render/swapchain.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/render/wlr_texture.h>

/* A shell that never maps its start-up window must not leave the splash up
 * for good. */
#define WILD_BOOT_TIMEOUT_S 20

static enum { BOOT_UNKNOWN, BOOT_ACTIVE, BOOT_DONE } state;
static struct wlr_texture *texture;
static int texture_width = -1;
static guint timeout_id;


static void
wild_boot_end (void)
{
  PhocDesktop *desktop = phoc_server_get_desktop (phoc_server_get_default ());
  PhocOutput *output;

  if (state == BOOT_DONE)
    return;

  state = BOOT_DONE;
  g_clear_handle_id (&timeout_id, g_source_remove);
  g_clear_pointer (&texture, wlr_texture_destroy);

  if (desktop) {
    wl_list_for_each (output, &desktop->outputs, link)
      phoc_output_damage_whole (output);
  }
}


static gboolean
on_timeout (gpointer user_data)
{
  timeout_id = 0;
  g_message ("No start-up window from the shell after %d s, showing the session",
             WILD_BOOT_TIMEOUT_S);
  wild_boot_end ();
  return G_SOURCE_REMOVE;
}


gboolean
wild_boot_active (void)
{
  if (G_UNLIKELY (state == BOOT_UNKNOWN)) {
    const char *dir = g_getenv ("WILD_COMPOSITOR_BOOT_IMAGE_DIR");

    if (dir && *dir) {
      state = BOOT_ACTIVE;
      timeout_id = g_timeout_add_seconds (WILD_BOOT_TIMEOUT_S, on_timeout, NULL);
    } else {
      state = BOOT_DONE;
    }
  }

  return state == BOOT_ACTIVE;
}


/* Loaded once for the output width, and only drawn at exactly that width:
 * the picture's pixels are where Plymouth put its sprites. */
static struct wlr_texture *
get_texture (int width)
{
  g_autofree char *path = NULL;
  cairo_surface_t *surface;
  cairo_format_t format;

  if (width == texture_width)
    return texture;

  g_clear_pointer (&texture, wlr_texture_destroy);
  texture_width = width;

  path = g_strdup_printf ("%s/handover-%d.png", g_getenv ("WILD_COMPOSITOR_BOOT_IMAGE_DIR"), width);
  surface = cairo_image_surface_create_from_png (path);
  format = cairo_image_surface_get_format (surface);
  if (cairo_surface_status (surface) == CAIRO_STATUS_SUCCESS &&
      (format == CAIRO_FORMAT_ARGB32 || format == CAIRO_FORMAT_RGB24)) {
    PhocRenderer *renderer = phoc_server_get_renderer (phoc_server_get_default ());

    cairo_surface_flush (surface);
    texture = wlr_texture_from_pixels (phoc_renderer_get_wlr_renderer (renderer),
                                       format == CAIRO_FORMAT_ARGB32 ?
                                       DRM_FORMAT_ARGB8888 : DRM_FORMAT_XRGB8888,
                                       cairo_image_surface_get_stride (surface),
                                       cairo_image_surface_get_width (surface),
                                       cairo_image_surface_get_height (surface),
                                       cairo_image_surface_get_data (surface));
  } else {
    g_debug ("No boot frame for %d px: %s", width, path);
  }
  cairo_surface_destroy (surface);

  return texture;
}


static void
draw (struct wlr_render_pass   *pass,
      int                       width,
      int                       height,
      enum wl_output_transform  transform,
      const pixman_region32_t  *clip)
{
  struct wlr_texture *tex;

  wlr_render_pass_add_rect (pass, &(struct wlr_render_rect_options){
      .box = { .width = width, .height = height },
      .color = { 0.0f, 0.0f, 0.0f, 1.0f },
      .clip = clip,
    });

  /* The picture is drawn for a portrait panel the right way up. */
  if (transform != WL_OUTPUT_TRANSFORM_NORMAL)
    return;

  tex = get_texture (width);
  if (!tex)
    return;

  wlr_render_pass_add_texture (pass, &(struct wlr_render_texture_options){
      .texture = tex,
      .dst_box = {
        .x = (width - (int)tex->width) / 2,
        .y = 0,
        .width = tex->width,
        .height = tex->height,
      },
      .clip = clip,
      .transform = WL_OUTPUT_TRANSFORM_NORMAL,
      .filter_mode = WLR_SCALE_FILTER_NEAREST,
    });
}


/**
 * wild_boot_first_frame:
 * @output: The output being enabled
 * @pending: Its first state, with the mode set
 *
 * Gives the enabling commit a buffer with the boot frame in it. Without one
 * wlroots commits an empty buffer, and the panel shows black.
 */
void
wild_boot_first_frame (PhocOutput *output, struct wlr_output_state *pending)
{
  struct wlr_output *wlr_output = output->wlr_output;
  enum wl_output_transform transform = wlr_output->transform;
  struct wlr_render_pass *pass;
  struct wlr_buffer *buffer;

  if (!wild_boot_active ())
    return;

  if (!(pending->committed & WLR_OUTPUT_STATE_ENABLED) || !pending->enabled)
    return;

  if (pending->committed & WLR_OUTPUT_STATE_TRANSFORM)
    transform = pending->transform;

  if (!wlr_output_configure_primary_swapchain (wlr_output, pending, &wlr_output->swapchain))
    return;

  buffer = wlr_swapchain_acquire (wlr_output->swapchain, NULL);
  if (!buffer)
    return;

  pass = wlr_renderer_begin_buffer_pass (wlr_output->renderer, buffer, NULL);
  if (pass) {
    draw (pass, buffer->width, buffer->height, transform, NULL);
    if (wlr_render_pass_submit (pass))
      wlr_output_state_set_buffer (pending, buffer);
  }
  wlr_buffer_unlock (buffer);
}


/**
 * wild_boot_render:
 * @output: The output being drawn
 * @pass: Its render pass
 * @clip: The damage, in buffer coordinates
 *
 * Returns: %TRUE when the boot frame was drawn and nothing else should be.
 */
gboolean
wild_boot_render (PhocOutput *output, struct wlr_render_pass *pass, const pixman_region32_t *clip)
{
  struct wlr_output *wlr_output = output->wlr_output;

  if (!wild_boot_active ())
    return FALSE;

  draw (pass, wlr_output->width, wlr_output->height, wlr_output->transform, clip);
  return TRUE;
}


void
wild_boot_layer_mapped (const char *namespace)
{
  if (state == BOOT_ACTIVE && g_strcmp0 (namespace, "wild-boot") == 0)
    wild_boot_end ();
}
