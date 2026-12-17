/*
 * Copyright (C) 2026 Wild OS contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#define G_LOG_DOMAIN "phoc-wild-clipboard"

#include "phoc-config.h"

#include "view.h"
#include "wild-clipboard.h"

#include <gio/gio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
  struct wlr_data_source  base;
  struct wlr_data_source *source;
  PhocSeat               *seat;
  char                   *owner;
  struct wl_listener      source_destroy;
} WildClipboardSource;

static const struct wlr_data_source_impl proxy_impl;


static const char *
focused_app (PhocSeat *seat)
{
  PhocView *view = phoc_seat_get_focus_view (seat);

  return view ? phoc_view_get_app_id (view) : NULL;
}


static void
note_reader (const char *app)
{
  g_autofree char *path = g_build_filename (g_get_user_runtime_dir (), "wildos", "clipboard-read", NULL);
  g_autofree char *line = g_strdup_printf ("%s\n", app);

  g_file_set_contents (path, line, -1, NULL);
}


static void
proxy_send (struct wlr_data_source *wlr_source, const char *mime_type, int32_t fd)
{
  WildClipboardSource *self = wl_container_of (wlr_source, self, base);
  const char *reader = focused_app (self->seat);

  if (!self->source) {
    close (fd);
    return;
  }
  /* Only another app reading counts, not the one that copied. */
  if (reader && g_strcmp0 (reader, self->owner) != 0)
    note_reader (reader);
  wlr_data_source_send (self->source, mime_type, fd);
}


static void
proxy_destroy (struct wlr_data_source *wlr_source)
{
  WildClipboardSource *self = wl_container_of (wlr_source, self, base);

  if (self->source)
    wl_list_remove (&self->source_destroy.link);
  g_free (self->owner);
  g_free (self);
}


static const struct wlr_data_source_impl proxy_impl = {
  .send = proxy_send,
  .destroy = proxy_destroy,
};


static void
on_source_destroy (struct wl_listener *listener, void *data)
{
  WildClipboardSource *self = wl_container_of (listener, self, source_destroy);

  wl_list_remove (&self->source_destroy.link);
  self->source = NULL;
  /* The copy is gone with the app that made it. */
  wlr_data_source_destroy (&self->base);
}


struct wlr_data_source *
wild_clipboard_wrap (PhocSeat *seat, struct wlr_data_source *source)
{
  WildClipboardSource *self;
  char **mime;

  if (!source)
    return NULL;

  self = g_new0 (WildClipboardSource, 1);
  wlr_data_source_init (&self->base, &proxy_impl);
  wl_array_for_each (mime, &source->mime_types) {
    char **copy = wl_array_add (&self->base.mime_types, sizeof (*copy));

    *copy = strdup (*mime);
  }
  self->source = source;
  self->seat = seat;
  self->owner = g_strdup (focused_app (seat));
  self->source_destroy.notify = on_source_destroy;
  wl_signal_add (&source->events.destroy, &self->source_destroy);
  return &self->base;
}
