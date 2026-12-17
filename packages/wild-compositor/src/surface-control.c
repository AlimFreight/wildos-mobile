/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * wild-surface-control-v1: the shell positions, scales, clips and fades live
 * app windows and its own layer surfaces, in transactions that can wait for
 * one of the shell's own commits. See protocols/wild-surface-control-v1.xml.
 *
 * The compositor keeps one state per control and the renderer reads it while
 * drawing; nothing here renders or animates. Each change damages the old and
 * the new on-screen area of the target, so a still screen stays free of
 * repaints and wakeups.
 */

#define G_LOG_DOMAIN "wild-surface-control"

#include "phoc-config.h"

#include "desktop.h"
#include "layer-surface.h"
#include "output.h"
#include "server.h"
#include "surface-control.h"
#include "view.h"
#include "wild-input.h"

#include "wild-surface-control-v1-protocol.h"

#include <math.h>
#include <string.h>
#include <unistd.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_foreign_toplevel_management_v1.h>
#include <wlr/types/wlr_layer_shell_v1.h>

#define MANAGER_VERSION 2
#define SYNC_TIMEOUT_MS 100
#define MAX_SCALE 4.0

/* Executables allowed to bind the global unless WILD_SURFACE_CONTROL_CLIENTS
 * (colon separated paths) says otherwise. */
#define DEFAULT_CLIENTS "/usr/libexec/wild-shell:/usr/bin/wild-surface-demo:/usr/bin/wild-gesture-test"

typedef struct {
  double   pos_x, pos_y;
  gboolean has_pos;
  double   scale;
  struct wlr_fbox crop;      /* width 0: none */
  double   opacity;
  double   radius;
  gboolean visible;
  PhocSurfaceControl *above; /* a layer control, holds a ref */
} ControlState;

struct _PhocSurfaceControl {
  int                 refs;
  struct wl_resource *resource;
  struct wl_list      link;  /* all controls */

  PhocView           *view;  /* weak */
  PhocLayerSurface   *layer; /* weak */

  ControlState        state;
  struct wlr_box      sent_geometry;
  gboolean            geometry_sent;
  guint               touch_serial;
};

typedef enum {
  OP_POSITION,
  OP_SCALE,
  OP_CROP,
  OP_OPACITY,
  OP_RADIUS,
  OP_VISIBLE,
  OP_ABOVE,
  OP_RESET,
} OpKind;

typedef struct {
  OpKind              kind;
  PhocSurfaceControl *control;
  PhocSurfaceControl *sibling;
  double              v[4];
} Op;

typedef struct {
  struct wl_resource *resource; /* NULL once applied */
  struct wl_client   *client;
  GArray             *ops;

  /* Waiting for the sync surface */
  struct wl_list      link;
  struct wlr_surface *surface;
  struct wl_listener  surface_commit;
  struct wl_listener  surface_destroy;
  struct wl_event_source *timeout;
} Transaction;

static struct {
  struct wl_display *display;
  struct wl_global  *global;
  struct wl_list     controls;
  struct wl_list     waiting;
  GQuark             quark;
  guint              active;
  guint              serial;
  struct wl_list     resources;    /* bound managers, for wake_double_tap */
  struct wl_resource *edge_swipe;  /* the one active wild_edge_swipe_v1 */
  double             edge_left, edge_right;
} manager;

static const struct wild_surface_control_v1_interface control_impl;
static const struct wild_surface_transaction_v1_interface transaction_impl;


static const ControlState identity_state = {
  .scale = 1.0,
  .opacity = 1.0,
  .visible = TRUE,
};


static PhocSurfaceControl *
control_ref (PhocSurfaceControl *self)
{
  self->refs++;
  return self;
}


static void
control_unref (PhocSurfaceControl *self)
{
  if (--self->refs > 0)
    return;

  g_clear_pointer (&self->state.above, control_unref);
  g_free (self);
}


static gboolean
state_is_identity (const ControlState *s)
{
  return !s->has_pos && s->scale == 1.0 && s->crop.width <= 0 && s->opacity == 1.0 &&
    s->radius == 0.0 && s->visible && s->above == NULL;
}


static gboolean
control_has_target (PhocSurfaceControl *self)
{
  return self->view != NULL || self->layer != NULL;
}


static void
damage_target (PhocSurfaceControl *self)
{
  PhocDesktop *desktop = phoc_server_get_desktop (phoc_server_get_default ());
  PhocOutput *output;

  /* Nothing to draw on once the compositor is shutting down */
  if (!manager.global)
    return;

  if (self->view && !phoc_view_is_mapped (self->view))
    return;

  wl_list_for_each (output, &desktop->outputs, link) {
    if (self->view)
      phoc_output_damage_from_view (output, self->view, true);
    else if (self->layer && phoc_layer_surface_get_output (self->layer) == output)
      phoc_output_damage_from_layer_surface (output, self->layer, TRUE);
  }
}


static void
damage_all_outputs (void)
{
  PhocDesktop *desktop = phoc_server_get_desktop (phoc_server_get_default ());
  PhocOutput *output;

  if (!manager.global)
    return;

  wl_list_for_each (output, &desktop->outputs, link)
    phoc_output_damage_whole (output);
}


static void
recount_active (void)
{
  PhocSurfaceControl *control;
  guint active = 0;

  wl_list_for_each (control, &manager.controls, link) {
    if (control_has_target (control) && !state_is_identity (&control->state))
      active++;
  }

  /* Going from none to some (or back) switches the renderer between its
   * fullscreen path and the full stack, so the whole screen changes. */
  if ((active == 0) != (manager.active == 0))
    damage_all_outputs ();

  manager.active = active;
}


static void
control_set_state (PhocSurfaceControl *self, const ControlState *state)
{
  PhocSurfaceControl *old_above = self->state.above;

  self->state = *state;
  if (self->state.above)
    control_ref (self->state.above);
  if (old_above)
    control_unref (old_above);
}


static void
on_view_finalized (gpointer data, GObject *where_the_object_was)
{
  PhocSurfaceControl *self = data;

  self->view = NULL;
  if (self->resource)
    wild_surface_control_v1_send_closed (self->resource);
  recount_active ();
}


static void
on_layer_finalized (gpointer data, GObject *where_the_object_was)
{
  PhocSurfaceControl *self = data;

  self->layer = NULL;
  if (self->resource)
    wild_surface_control_v1_send_closed (self->resource);
  recount_active ();
}


static void
control_detach (PhocSurfaceControl *self)
{
  if (self->view) {
    damage_target (self);
    g_object_set_qdata (G_OBJECT (self->view), manager.quark, NULL);
    g_object_weak_unref (G_OBJECT (self->view), on_view_finalized, self);
    self->view = NULL;
  }
  if (self->layer) {
    damage_target (self);
    g_object_set_qdata (G_OBJECT (self->layer), manager.quark, NULL);
    g_object_weak_unref (G_OBJECT (self->layer), on_layer_finalized, self);
    self->layer = NULL;
  }
}


static void
control_handle_resource_destroy (struct wl_resource *resource)
{
  PhocSurfaceControl *self = wl_resource_get_user_data (resource);

  control_detach (self);
  self->resource = NULL;
  wl_list_remove (&self->link);
  wl_list_init (&self->link);
  control_set_state (self, &identity_state);
  recount_active ();

  /* Views placed above this surface fall back to their normal place */
  PhocSurfaceControl *other;
  wl_list_for_each (other, &manager.controls, link) {
    if (other->state.above == self) {
      ControlState s = other->state;
      damage_target (other);
      s.above = NULL;
      control_set_state (other, &s);
      damage_target (other);
    }
  }

  control_unref (self);
}


static void
handle_control_destroy (struct wl_client *client, struct wl_resource *resource)
{
  wl_resource_destroy (resource);
}


static const struct wild_surface_control_v1_interface control_impl = {
  .destroy = handle_control_destroy,
};


static PhocSurfaceControl *
control_from_resource (struct wl_resource *resource)
{
  g_assert (wl_resource_instance_of (resource, &wild_surface_control_v1_interface, &control_impl));
  return wl_resource_get_user_data (resource);
}


static PhocSurfaceControl *
control_new (struct wl_client *client, struct wl_resource *manager_resource, uint32_t id)
{
  PhocSurfaceControl *self = g_new0 (PhocSurfaceControl, 1);

  self->refs = 1;
  self->state = identity_state;
  self->resource = wl_resource_create (client, &wild_surface_control_v1_interface,
                                       wl_resource_get_version (manager_resource), id);
  if (!self->resource) {
    g_free (self);
    wl_client_post_no_memory (client);
    return NULL;
  }
  wl_resource_set_implementation (self->resource, &control_impl, self,
                                  control_handle_resource_destroy);
  wl_list_insert (&manager.controls, &self->link);

  return self;
}

/* {{{ Geometry */

static gboolean
control_get_geometry (PhocSurfaceControl *self, PhocOutput **output_out, struct wlr_fbox *geo)
{
  PhocOutput *output = NULL;

  if (self->view) {
    PhocView *view = self->view;
    struct wlr_box g;
    float vs;

    if (!phoc_view_is_mapped (view))
      return FALSE;

    output = phoc_view_get_output (view);
    if (!output)
      return FALSE;

    vs = phoc_view_get_scale (view);
    phoc_view_get_geometry (view, &g);
    *geo = (struct wlr_fbox) {
      .x = (view->box.x - output->lx + g.x) * vs,
      .y = (view->box.y - output->ly + g.y) * vs,
      .width = g.width * vs,
      .height = g.height * vs,
    };
  } else if (self->layer) {
    output = phoc_layer_surface_get_output (self->layer);
    if (!output)
      return FALSE;

    *geo = (struct wlr_fbox) {
      .x = self->layer->geo.x,
      .y = self->layer->geo.y,
      .width = self->layer->geo.width,
      .height = self->layer->geo.height,
    };
  } else {
    return FALSE;
  }

  if (output_out)
    *output_out = output;
  return TRUE;
}


static void
control_send_geometry (PhocSurfaceControl *self)
{
  PhocOutput *output;
  struct wlr_fbox geo;
  struct wlr_box box;

  if (!self->resource || !control_get_geometry (self, &output, &geo))
    return;

  box = (struct wlr_box) {
    .x = lround (geo.x) + output->lx,
    .y = lround (geo.y) + output->ly,
    .width = lround (geo.width),
    .height = lround (geo.height),
  };

  if (self->geometry_sent && wlr_box_equal (&box, &self->sent_geometry))
    return;

  self->sent_geometry = box;
  self->geometry_sent = TRUE;
  wild_surface_control_v1_send_geometry (self->resource, box.x, box.y, box.width, box.height);
}

/**
 * phoc_surface_control_update_geometries:
 *
 * Tells the shell about windows that moved or resized. Called once per
 * output frame: anything that changes a window's rectangle damages the
 * screen, so this never needs a wakeup of its own.
 */
void
phoc_surface_control_update_geometries (void)
{
  PhocSurfaceControl *control;

  wl_list_for_each (control, &manager.controls, link)
    control_send_geometry (control);
}

/* }}} */

/* {{{ Transactions */

static void
transaction_free (Transaction *self)
{
  for (guint i = 0; i < self->ops->len; i++) {
    Op *op = &g_array_index (self->ops, Op, i);

    control_unref (op->control);
    if (op->sibling)
      control_unref (op->sibling);
  }
  g_array_unref (self->ops);
  g_free (self);
}


static void
apply_op (PhocSurfaceControl *control, const Op *op)
{
  ControlState s = control->state;

  switch (op->kind) {
  case OP_POSITION:
    s.pos_x = op->v[0];
    s.pos_y = op->v[1];
    s.has_pos = TRUE;
    break;
  case OP_SCALE:
    s.scale = op->v[0];
    break;
  case OP_CROP:
    s.crop = (struct wlr_fbox) { op->v[0], op->v[1], op->v[2], op->v[3] };
    if (s.crop.width <= 0 || s.crop.height <= 0)
      s.crop = (struct wlr_fbox) { 0 };
    break;
  case OP_OPACITY:
    s.opacity = op->v[0];
    break;
  case OP_RADIUS:
    s.radius = op->v[0];
    break;
  case OP_VISIBLE:
    s.visible = op->v[0] != 0.0;
    break;
  case OP_ABOVE:
    s.above = (op->sibling && op->sibling->layer) ? op->sibling : NULL;
    break;
  case OP_RESET:
    s = identity_state;
    break;
  default:
    g_assert_not_reached ();
  }

  control_set_state (control, &s);
}


static void
transaction_commit (Transaction *self)
{
  guint serial = ++manager.serial;

  /* Damage where every touched target is now, change them all, then damage
   * where they are drawn after: one frame shows the whole transaction. */
  for (guint i = 0; i < self->ops->len; i++) {
    Op *op = &g_array_index (self->ops, Op, i);

    if (!control_has_target (op->control) || op->control->touch_serial == serial)
      continue;
    op->control->touch_serial = serial;
    damage_target (op->control);
  }

  for (guint i = 0; i < self->ops->len; i++) {
    Op *op = &g_array_index (self->ops, Op, i);

    if (control_has_target (op->control))
      apply_op (op->control, op);
  }

  /* Before damaging the new area: lookups are skipped while nothing is active */
  recount_active ();

  for (guint i = 0; i < self->ops->len; i++) {
    Op *op = &g_array_index (self->ops, Op, i);

    if (op->control->touch_serial == serial) {
      op->control->touch_serial = 0;
      damage_target (op->control);
    }
  }
}


static void
transaction_stop_waiting (Transaction *self)
{
  wl_list_remove (&self->link);
  wl_list_remove (&self->surface_commit.link);
  wl_list_remove (&self->surface_destroy.link);
  g_clear_pointer (&self->timeout, wl_event_source_remove);
  self->surface = NULL;
}


static void
transaction_fire (Transaction *self);

/* A client's transactions land in the order it applied them. Each waits for
 * its own sync surface (or the timeout), so a later one could otherwise go
 * first: the shell's release of a window (applied at once) overtaken by the
 * last frame of the animation before it, still waiting for the shell's next
 * frame, left the window moved for good, taking no touches and blocking
 * Back. */
static void
transaction_flush_before (struct wl_client *client, Transaction *until)
{
  Transaction *t, *tmp;

  wl_list_for_each_safe (t, tmp, &manager.waiting, link) {
    if (t == until)
      break;
    if (t->client == client)
      transaction_fire (t);
  }
}


static void
transaction_fire (Transaction *self)
{
  transaction_flush_before (self->client, self);
  transaction_stop_waiting (self);
  transaction_commit (self);
  transaction_free (self);
}


static void
handle_sync_surface_commit (struct wl_listener *listener, void *data)
{
  Transaction *self = wl_container_of (listener, self, surface_commit);

  transaction_fire (self);
}


static void
handle_sync_surface_destroy (struct wl_listener *listener, void *data)
{
  Transaction *self = wl_container_of (listener, self, surface_destroy);

  transaction_fire (self);
}


static int
handle_sync_timeout (void *data)
{
  Transaction *self = data;

  g_debug ("sync surface %p did not commit in %d ms, applying anyway", self->surface,
           SYNC_TIMEOUT_MS);
  transaction_fire (self);
  return 0;
}


static void
transaction_handle_resource_destroy (struct wl_resource *resource)
{
  Transaction *self = wl_resource_get_user_data (resource);

  /* Applied transactions live on without their resource until they fire */
  if (self == NULL)
    return;

  transaction_free (self);
}


static Transaction *
transaction_from_resource (struct wl_resource *resource)
{
  g_assert (wl_resource_instance_of (resource, &wild_surface_transaction_v1_interface,
                                     &transaction_impl));
  return wl_resource_get_user_data (resource);
}


static void
transaction_add (struct wl_resource *resource,
                 struct wl_resource *control_resource,
                 OpKind              kind,
                 struct wl_resource *sibling_resource,
                 double a, double b, double c, double d)
{
  Transaction *self = transaction_from_resource (resource);
  PhocSurfaceControl *control = control_from_resource (control_resource);
  Op op = { .kind = kind, .v = { a, b, c, d } };

  if (wl_resource_get_client (control_resource) != wl_resource_get_client (resource)) {
    wl_resource_post_error (resource, WILD_SURFACE_TRANSACTION_V1_ERROR_FOREIGN_CONTROL,
                            "control belongs to another client");
    return;
  }

  op.control = control_ref (control);
  if (sibling_resource) {
    PhocSurfaceControl *sibling = control_from_resource (sibling_resource);

    if (sibling->view || control->layer) {
      control_unref (control);
      wl_resource_post_error (resource, WILD_SURFACE_TRANSACTION_V1_ERROR_INVALID_VALUE,
                              "only app windows can be placed, and only above layer surfaces");
      return;
    }
    op.sibling = control_ref (sibling);
  }

  g_array_append_val (self->ops, op);
}


static void
handle_transaction_destroy (struct wl_client *client, struct wl_resource *resource)
{
  wl_resource_destroy (resource);
}


static void
handle_set_position (struct wl_client *client, struct wl_resource *resource,
                     struct wl_resource *control, wl_fixed_t x, wl_fixed_t y)
{
  transaction_add (resource, control, OP_POSITION, NULL,
                   wl_fixed_to_double (x), wl_fixed_to_double (y), 0, 0);
}


static void
handle_set_scale (struct wl_client *client, struct wl_resource *resource,
                  struct wl_resource *control, wl_fixed_t scale)
{
  double s = wl_fixed_to_double (scale);

  if (s <= 0.0 || s > MAX_SCALE) {
    wl_resource_post_error (resource, WILD_SURFACE_TRANSACTION_V1_ERROR_INVALID_VALUE,
                            "scale %f out of range", s);
    return;
  }
  transaction_add (resource, control, OP_SCALE, NULL, s, 0, 0, 0);
}


static void
handle_set_crop (struct wl_client *client, struct wl_resource *resource,
                 struct wl_resource *control,
                 wl_fixed_t x, wl_fixed_t y, wl_fixed_t width, wl_fixed_t height)
{
  if (width < 0 || height < 0) {
    wl_resource_post_error (resource, WILD_SURFACE_TRANSACTION_V1_ERROR_INVALID_VALUE,
                            "negative crop size");
    return;
  }
  transaction_add (resource, control, OP_CROP, NULL,
                   wl_fixed_to_double (x), wl_fixed_to_double (y),
                   wl_fixed_to_double (width), wl_fixed_to_double (height));
}


static void
handle_set_opacity (struct wl_client *client, struct wl_resource *resource,
                    struct wl_resource *control, wl_fixed_t opacity)
{
  double o = wl_fixed_to_double (opacity);

  if (o < 0.0 || o > 1.0) {
    wl_resource_post_error (resource, WILD_SURFACE_TRANSACTION_V1_ERROR_INVALID_VALUE,
                            "opacity %f out of range", o);
    return;
  }
  transaction_add (resource, control, OP_OPACITY, NULL, o, 0, 0, 0);
}


static void
handle_set_corner_radius (struct wl_client *client, struct wl_resource *resource,
                          struct wl_resource *control, wl_fixed_t radius)
{
  double r = wl_fixed_to_double (radius);

  if (r < 0.0) {
    wl_resource_post_error (resource, WILD_SURFACE_TRANSACTION_V1_ERROR_INVALID_VALUE,
                            "negative radius");
    return;
  }
  transaction_add (resource, control, OP_RADIUS, NULL, r, 0, 0, 0);
}


static void
handle_set_visible (struct wl_client *client, struct wl_resource *resource,
                    struct wl_resource *control, uint32_t visible)
{
  transaction_add (resource, control, OP_VISIBLE, NULL, visible ? 1 : 0, 0, 0, 0);
}


static void
handle_place_above (struct wl_client *client, struct wl_resource *resource,
                    struct wl_resource *control, struct wl_resource *sibling)
{
  transaction_add (resource, control, OP_ABOVE, sibling, 0, 0, 0, 0);
}


static void
handle_reset (struct wl_client *client, struct wl_resource *resource,
              struct wl_resource *control)
{
  transaction_add (resource, control, OP_RESET, NULL, 0, 0, 0, 0);
}


static void
handle_apply (struct wl_client *client, struct wl_resource *resource,
              struct wl_resource *sync_surface_resource)
{
  Transaction *self = transaction_from_resource (resource);
  struct wlr_surface *surface = NULL;

  if (sync_surface_resource)
    surface = wlr_surface_from_resource (sync_surface_resource);

  /* From here on the transaction belongs to the compositor */
  self->client = client;
  self->resource = NULL;
  wl_resource_set_user_data (resource, NULL);
  wl_resource_destroy (resource);

  if (!surface) {
    transaction_flush_before (client, NULL);
    transaction_commit (self);
    transaction_free (self);
    return;
  }

  self->surface = surface;
  wl_list_insert (manager.waiting.prev, &self->link);
  self->surface_commit.notify = handle_sync_surface_commit;
  wl_signal_add (&surface->events.commit, &self->surface_commit);
  self->surface_destroy.notify = handle_sync_surface_destroy;
  wl_signal_add (&surface->events.destroy, &self->surface_destroy);
  self->timeout = wl_event_loop_add_timer (wl_display_get_event_loop (manager.display),
                                           handle_sync_timeout, self);
  wl_event_source_timer_update (self->timeout, SYNC_TIMEOUT_MS);
}


static const struct wild_surface_transaction_v1_interface transaction_impl = {
  .destroy = handle_transaction_destroy,
  .set_position = handle_set_position,
  .set_scale = handle_set_scale,
  .set_crop = handle_set_crop,
  .set_opacity = handle_set_opacity,
  .set_corner_radius = handle_set_corner_radius,
  .set_visible = handle_set_visible,
  .place_above = handle_place_above,
  .reset = handle_reset,
  .apply = handle_apply,
};

/* }}} */

/* {{{ Manager */

static void
handle_manager_destroy (struct wl_client *client, struct wl_resource *resource)
{
  wl_resource_destroy (resource);
}


static void
handle_get_toplevel_control (struct wl_client   *client,
                             struct wl_resource *resource,
                             uint32_t            id,
                             struct wl_resource *toplevel)
{
  struct wlr_foreign_toplevel_handle_v1 *handle = wl_resource_get_user_data (toplevel);
  PhocSurfaceControl *self;
  PhocView *view = handle ? handle->data : NULL;

  if (view && g_object_get_qdata (G_OBJECT (view), manager.quark)) {
    wl_resource_post_error (resource, WILD_SURFACE_CONTROL_MANAGER_V1_ERROR_ALREADY_CONTROLLED,
                            "window already has a control");
    return;
  }

  self = control_new (client, resource, id);
  if (!self)
    return;

  if (!view) {
    wild_surface_control_v1_send_closed (self->resource);
    return;
  }

  self->view = view;
  g_object_set_qdata (G_OBJECT (view), manager.quark, self);
  g_object_weak_ref (G_OBJECT (view), on_view_finalized, self);
  control_send_geometry (self);
}


static void
handle_get_layer_control (struct wl_client   *client,
                          struct wl_resource *resource,
                          uint32_t            id,
                          struct wl_resource *surface_resource)
{
  struct wlr_surface *surface = wlr_surface_from_resource (surface_resource);
  struct wlr_layer_surface_v1 *wlr_layer = wlr_layer_surface_v1_try_from_wlr_surface (surface);
  PhocLayerSurface *layer = wlr_layer ? wlr_layer->data : NULL;
  PhocSurfaceControl *self;

  if (!layer || wl_resource_get_client (surface_resource) != client) {
    wl_resource_post_error (resource, WILD_SURFACE_CONTROL_MANAGER_V1_ERROR_INVALID_SURFACE,
                            "not a layer surface of this client");
    return;
  }

  if (g_object_get_qdata (G_OBJECT (layer), manager.quark)) {
    wl_resource_post_error (resource, WILD_SURFACE_CONTROL_MANAGER_V1_ERROR_ALREADY_CONTROLLED,
                            "surface already has a control");
    return;
  }

  self = control_new (client, resource, id);
  if (!self)
    return;

  self->layer = layer;
  g_object_set_qdata (G_OBJECT (layer), manager.quark, self);
  g_object_weak_ref (G_OBJECT (layer), on_layer_finalized, self);
  control_send_geometry (self);
}


static void
handle_create_transaction (struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
  Transaction *self = g_new0 (Transaction, 1);

  self->ops = g_array_new (FALSE, FALSE, sizeof (Op));
  self->resource = wl_resource_create (client, &wild_surface_transaction_v1_interface,
                                       wl_resource_get_version (resource), id);
  if (!self->resource) {
    g_array_unref (self->ops);
    g_free (self);
    wl_client_post_no_memory (client);
    return;
  }
  wl_list_init (&self->link);
  wl_resource_set_implementation (self->resource, &transaction_impl, self,
                                  transaction_handle_resource_destroy);
}



/* {{{ Version 2: edge swipes, Back, double tap to wake */

static void
handle_edge_swipe_resource_destroy (struct wl_resource *resource)
{
  if (manager.edge_swipe != resource)
    return;

  wild_input_cancel_edge ();
  manager.edge_swipe = NULL;
  manager.edge_left = manager.edge_right = 0;
}


static void
handle_edge_swipe_destroy (struct wl_client *client, struct wl_resource *resource)
{
  wl_resource_destroy (resource);
}


static void
handle_edge_swipe_set_widths (struct wl_client *client, struct wl_resource *resource,
                              wl_fixed_t left, wl_fixed_t right)
{
  if (manager.edge_swipe != resource)
    return;

  manager.edge_left = MAX (0.0, wl_fixed_to_double (left));
  manager.edge_right = MAX (0.0, wl_fixed_to_double (right));
  g_message ("edge swipes claimed: left %.0f, right %.0f", manager.edge_left, manager.edge_right);
  if (manager.edge_left == 0 && manager.edge_right == 0)
    wild_input_cancel_edge ();
}


static const struct wild_edge_swipe_v1_interface edge_swipe_impl = {
  .destroy = handle_edge_swipe_destroy,
  .set_widths = handle_edge_swipe_set_widths,
};


static void
handle_get_edge_swipe (struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
  struct wl_resource *edge_swipe;

  edge_swipe = wl_resource_create (client, &wild_edge_swipe_v1_interface,
                                   wl_resource_get_version (resource), id);
  if (!edge_swipe) {
    wl_client_post_no_memory (client);
    return;
  }
  wl_resource_set_implementation (edge_swipe, &edge_swipe_impl, NULL,
                                  handle_edge_swipe_resource_destroy);

  if (manager.edge_swipe) {
    wild_edge_swipe_v1_send_cancel (edge_swipe);
    return;
  }
  manager.edge_swipe = edge_swipe;
}


static void
handle_send_back (struct wl_client *client, struct wl_resource *resource,
                  struct wl_resource *toplevel)
{
  struct wlr_foreign_toplevel_handle_v1 *handle = toplevel ? wl_resource_get_user_data (toplevel) : NULL;
  PhocView *view = handle ? handle->data : NULL;
  const char *app_id;
  gboolean escape;

  /* A handle whose window is gone: nothing to go back in */
  if (toplevel && !view) {
    wild_surface_control_manager_v1_send_back_sent (resource,
                                                    WILD_SURFACE_CONTROL_MANAGER_V1_BACK_KEY_BACK,
                                                    "");
    return;
  }

  app_id = wild_input_send_back (view, &escape);
  wild_surface_control_manager_v1_send_back_sent (resource,
                                                  escape ?
                                                  WILD_SURFACE_CONTROL_MANAGER_V1_BACK_KEY_ESCAPE :
                                                  WILD_SURFACE_CONTROL_MANAGER_V1_BACK_KEY_BACK,
                                                  app_id ?: "");
}


gboolean
phoc_surface_control_edge_widths (double *left, double *right)
{
  *left = manager.edge_left;
  *right = manager.edge_right;
  return manager.edge_swipe && (*left > 0 || *right > 0);
}


void
phoc_surface_control_edge_begin (guint edge, uint32_t time, double x, double y, const char *app_id)
{
  if (manager.edge_swipe)
    wild_edge_swipe_v1_send_begin (manager.edge_swipe, edge, time, wl_fixed_from_double (x),
                                   wl_fixed_from_double (y), app_id ?: "");
}


void
phoc_surface_control_edge_motion (uint32_t time, double x, double y)
{
  if (manager.edge_swipe)
    wild_edge_swipe_v1_send_motion (manager.edge_swipe, time, wl_fixed_from_double (x),
                                    wl_fixed_from_double (y));
}


void
phoc_surface_control_edge_end (uint32_t time, double x, double y)
{
  if (manager.edge_swipe)
    wild_edge_swipe_v1_send_end (manager.edge_swipe, time, wl_fixed_from_double (x),
                                 wl_fixed_from_double (y));
}


void
phoc_surface_control_edge_cancel (void)
{
  if (manager.edge_swipe)
    wild_edge_swipe_v1_send_cancel (manager.edge_swipe);
}


void
phoc_surface_control_wake_double_tap (double x, double y)
{
  struct wl_resource *resource;

  wl_resource_for_each (resource, &manager.resources) {
    if (wl_resource_get_version (resource) >= WILD_SURFACE_CONTROL_MANAGER_V1_WAKE_DOUBLE_TAP_SINCE_VERSION)
      wild_surface_control_manager_v1_send_wake_double_tap (resource, wl_fixed_from_double (x),
                                                             wl_fixed_from_double (y));
  }
}

/* }}} */


static const struct wild_surface_control_manager_v1_interface manager_impl = {
  .destroy = handle_manager_destroy,
  .get_toplevel_control = handle_get_toplevel_control,
  .get_layer_control = handle_get_layer_control,
  .create_transaction = handle_create_transaction,
  .get_edge_swipe = handle_get_edge_swipe,
  .send_back = handle_send_back,
};


static void
manager_handle_resource_destroy (struct wl_resource *resource)
{
  wl_list_remove (wl_resource_get_link (resource));
}


static void
manager_bind (struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
  struct wl_resource *resource;

  resource = wl_resource_create (client, &wild_surface_control_manager_v1_interface, version, id);
  if (!resource) {
    wl_client_post_no_memory (client);
    return;
  }
  wl_resource_set_implementation (resource, &manager_impl, NULL, manager_handle_resource_destroy);
  wl_list_insert (&manager.resources, wl_resource_get_link (resource));
}

/* }}} */

/**
 * phoc_surface_control_client_allowed:
 * @client: A Wayland client
 *
 * Only the shell gets to move other apps' windows. Clients are matched by
 * the executable of their process, as KWin does for its privileged
 * protocols.
 *
 * Returns: %TRUE if @client may bind the global
 */
gboolean
phoc_surface_control_client_allowed (const struct wl_client *client)
{
  g_autofree char *proc = NULL;
  g_autofree char *exe = NULL;
  g_auto (GStrv) allowed = NULL;
  const char *list;
  pid_t pid;

  wl_client_get_credentials ((struct wl_client *)client, &pid, NULL, NULL);
  proc = g_strdup_printf ("/proc/%d/exe", pid);
  exe = g_file_read_link (proc, NULL);
  if (!exe)
    return FALSE;

  list = g_getenv ("WILD_SURFACE_CONTROL_CLIENTS");
  allowed = g_strsplit (list ?: DEFAULT_CLIENTS, ":", -1);

  return g_strv_contains ((const char * const *)allowed, exe);
}


void
phoc_surface_control_init (struct wl_display *display)
{
  manager.display = display;
  manager.quark = g_quark_from_static_string ("wild-surface-control");
  wl_list_init (&manager.controls);
  wl_list_init (&manager.waiting);
  wl_list_init (&manager.resources);
  manager.global = wl_global_create (display, &wild_surface_control_manager_v1_interface,
                                     MANAGER_VERSION, NULL, manager_bind);
}


void
phoc_surface_control_finish (void)
{
  Transaction *t, *tmp;

  wl_list_for_each_safe (t, tmp, &manager.waiting, link) {
    transaction_stop_waiting (t);
    transaction_free (t);
  }
  g_clear_pointer (&manager.global, wl_global_destroy);
}


struct wl_global *
phoc_surface_control_get_global (void)
{
  return manager.global;
}


PhocSurfaceControl *
phoc_surface_control_for_view (PhocView *view)
{
  if (G_LIKELY (manager.active == 0) || view == NULL)
    return NULL;

  return g_object_get_qdata (G_OBJECT (view), manager.quark);
}


PhocSurfaceControl *
phoc_surface_control_for_layer_surface (PhocLayerSurface *layer_surface)
{
  if (G_LIKELY (manager.active == 0) || layer_surface == NULL)
    return NULL;

  return g_object_get_qdata (G_OBJECT (layer_surface), manager.quark);
}


gboolean
phoc_surface_control_any_active (void)
{
  return manager.active > 0;
}


gboolean
phoc_surface_control_is_active (PhocSurfaceControl *self)
{
  return self && !state_is_identity (&self->state);
}


gboolean
phoc_surface_control_is_hidden (PhocSurfaceControl *self)
{
  return self && !self->state.visible;
}

/**
 * phoc_surface_control_is_transformed:
 * @self: (nullable): A control
 *
 * Returns: %TRUE if the target is drawn somewhere else than its own
 *   rectangle. Such windows take no input: the shell is animating them.
 */
gboolean
phoc_surface_control_is_transformed (PhocSurfaceControl *self)
{
  if (!self)
    return FALSE;

  return self->state.has_pos || self->state.scale != 1.0 || self->state.crop.width > 0;
}


float
phoc_surface_control_get_opacity (PhocSurfaceControl *self)
{
  return self ? self->state.opacity : 1.0;
}


PhocLayerSurface *
phoc_surface_control_get_above (PhocSurfaceControl *self)
{
  if (!self || !self->state.above)
    return NULL;

  return self->state.above->layer;
}

/**
 * phoc_surface_control_get_views_above:
 * @layer_surface: A layer surface
 *
 * Returns: (transfer container): The views to draw straight after
 *   @layer_surface, or %NULL
 */
GList *
phoc_surface_control_get_views_above (PhocLayerSurface *layer_surface)
{
  PhocSurfaceControl *control;
  GList *views = NULL;

  if (G_LIKELY (manager.active == 0))
    return NULL;

  wl_list_for_each (control, &manager.controls, link) {
    if (control->view && control->state.above && control->state.above->layer == layer_surface)
      views = g_list_prepend (views, control->view);
  }

  return views;
}

/**
 * phoc_surface_control_get_transform:
 * @self: (nullable): A control
 * @output: The output being drawn
 * @xf: (out): The transform
 *
 * Returns: %TRUE if the target is drawn transformed, %FALSE if it is drawn
 *   as usual (@xf is then left alone).
 */
gboolean
phoc_surface_control_get_transform (PhocSurfaceControl   *self,
                                    PhocOutput           *output,
                                    PhocSurfaceTransform *xf)
{
  const ControlState *s;
  PhocOutput *target_output;
  struct wlr_fbox geo;

  if (!self || (!phoc_surface_control_is_transformed (self) && self->state.radius == 0.0))
    return FALSE;

  if (!control_get_geometry (self, &target_output, &geo))
    return FALSE;

  s = &self->state;
  *xf = (PhocSurfaceTransform) {
    .geo = geo,
    .crop = s->crop,
    .scale = s->scale,
    .radius = s->radius,
    .clip = s->crop.width > 0 || s->radius > 0,
  };

  if (s->has_pos) {
    xf->pos_x = s->pos_x - output->lx;
    xf->pos_y = s->pos_y - output->ly;
  } else {
    xf->pos_x = geo.x + s->crop.x + (target_output->lx - output->lx);
    xf->pos_y = geo.y + s->crop.y + (target_output->ly - output->ly);
  }

  return TRUE;
}

/**
 * phoc_surface_transform_box:
 * @xf: The transform
 * @box: A surface box in output-local logical units, before the view's scale
 * @view_scale: The view's scale-to-fit scale
 * @output_scale: The output's scale
 * @out: (out): Where @box is drawn, in output buffer pixels
 *
 * Both edges are rounded separately so neighbouring surfaces of a window
 * stay joined at any scale.
 */
void
phoc_surface_transform_box (const PhocSurfaceTransform *xf,
                            const struct wlr_box       *box,
                            float                       view_scale,
                            float                       output_scale,
                            struct wlr_box             *out)
{
  double x0 = xf->pos_x + (box->x * view_scale - xf->geo.x - xf->crop.x) * xf->scale;
  double y0 = xf->pos_y + (box->y * view_scale - xf->geo.y - xf->crop.y) * xf->scale;
  double x1 = x0 + box->width * view_scale * xf->scale;
  double y1 = y0 + box->height * view_scale * xf->scale;

  out->x = lround (x0 * output_scale);
  out->y = lround (y0 * output_scale);
  out->width = lround (x1 * output_scale) - out->x;
  out->height = lround (y1 * output_scale) - out->y;
}

/**
 * phoc_surface_transform_clip:
 * @xf: The transform
 * @output_scale: The output's scale
 * @out: (out): An uninitialised region, filled in when there is a clip
 *
 * The crop as drawn, with rounded corners made of one rectangle per pixel
 * row. That keeps the clip a plain region, which every wlroots renderer and
 * the damage tracking take as is.
 *
 * Returns: %TRUE if there is a clip and @out was initialised
 */
gboolean
phoc_surface_transform_clip (const PhocSurfaceTransform *xf,
                             float                       output_scale,
                             pixman_region32_t          *out)
{
  double w, h, r;
  int x0, y0, x1, y1, ri;

  if (!xf->clip)
    return FALSE;

  w = (xf->crop.width > 0 ? xf->crop.width : xf->geo.width) * xf->scale;
  h = (xf->crop.width > 0 ? xf->crop.height : xf->geo.height) * xf->scale;

  x0 = lround (xf->pos_x * output_scale);
  y0 = lround (xf->pos_y * output_scale);
  x1 = lround ((xf->pos_x + w) * output_scale);
  y1 = lround ((xf->pos_y + h) * output_scale);

  r = MIN (xf->radius * output_scale, MIN (x1 - x0, y1 - y0) / 2.0);
  ri = (int)ceil (r);

  if (ri <= 0) {
    pixman_region32_init_rect (out, x0, y0, MAX (x1 - x0, 0), MAX (y1 - y0, 0));
    return TRUE;
  }

  g_autofree pixman_box32_t *rects = g_new (pixman_box32_t, 2 * ri + 1);
  int n = 0;

  for (int row = 0; row < ri; row++) {
    double dy = r - (row + 0.5);
    int inset = (int)lround (r - sqrt (MAX (r * r - dy * dy, 0.0)));

    rects[n++] = (pixman_box32_t) { x0 + inset, y0 + row, x1 - inset, y0 + row + 1 };
  }
  if (y1 - ri > y0 + ri)
    rects[n++] = (pixman_box32_t) { x0, y0 + ri, x1, y1 - ri };
  for (int row = ri - 1; row >= 0; row--) {
    double dy = r - (row + 0.5);
    int inset = (int)lround (r - sqrt (MAX (r * r - dy * dy, 0.0)));

    rects[n++] = (pixman_box32_t) { x0 + inset, y1 - row - 1, x1 - inset, y1 - row };
  }

  pixman_region32_init_rects (out, rects, n);
  return TRUE;
}
