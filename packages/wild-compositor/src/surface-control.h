/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "layer-surface.h"
#include "output.h"
#include "view.h"

#include <glib.h>
#include <pixman.h>
#include <wayland-server-core.h>
#include <wlr/util/box.h>

G_BEGIN_DECLS

typedef struct _PhocSurfaceControl PhocSurfaceControl;

/*
 * How a controlled window is drawn on one output, in output-local logical
 * units. A point p of the window's content lands at
 *   pos + (p - geo.xy - crop.xy) * scale
 */
typedef struct _PhocSurfaceTransform {
  struct wlr_fbox geo;
  struct wlr_fbox crop;      /* relative to geo, width 0 when not cropped */
  double          pos_x, pos_y;
  double          scale;
  double          radius;
  gboolean        clip;      /* crop or rounded corners in effect */
} PhocSurfaceTransform;

void                phoc_surface_control_init               (struct wl_display *display);
void                phoc_surface_control_finish             (void);
struct wl_global   *phoc_surface_control_get_global         (void);
gboolean            phoc_surface_control_client_allowed     (const struct wl_client *client);

PhocSurfaceControl *phoc_surface_control_for_view           (PhocView *view);
PhocSurfaceControl *phoc_surface_control_for_layer_surface  (PhocLayerSurface *layer_surface);

gboolean            phoc_surface_control_any_active         (void);
gboolean            phoc_surface_control_is_hidden          (PhocSurfaceControl *self);
gboolean            phoc_surface_control_is_active          (PhocSurfaceControl *self);
gboolean            phoc_surface_control_is_transformed     (PhocSurfaceControl *self);
float               phoc_surface_control_get_opacity        (PhocSurfaceControl *self);
PhocLayerSurface   *phoc_surface_control_get_above          (PhocSurfaceControl *self);
GList              *phoc_surface_control_get_views_above    (PhocLayerSurface *layer_surface);

gboolean            phoc_surface_control_get_transform      (PhocSurfaceControl   *self,
                                                             PhocOutput           *output,
                                                             PhocSurfaceTransform *xf);
void                phoc_surface_transform_box              (const PhocSurfaceTransform *xf,
                                                             const struct wlr_box       *box,
                                                             float                       view_scale,
                                                             float                       output_scale,
                                                             struct wlr_box             *out);
gboolean            phoc_surface_transform_clip             (const PhocSurfaceTransform *xf,
                                                             float                       output_scale,
                                                             pixman_region32_t          *out);
void                phoc_surface_control_update_geometries  (void);

gboolean            phoc_surface_control_edge_widths        (double *left, double *right);
void                phoc_surface_control_edge_begin         (guint       edge,
                                                             uint32_t    time,
                                                             double      x,
                                                             double      y,
                                                             const char *app_id);
void                phoc_surface_control_edge_motion        (uint32_t time, double x, double y);
void                phoc_surface_control_edge_end           (uint32_t time, double x, double y);
void                phoc_surface_control_edge_cancel        (void);
void                phoc_surface_control_wake_double_tap    (double x, double y);

G_END_DECLS
