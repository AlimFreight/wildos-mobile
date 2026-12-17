/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "output.h"

#include <glib.h>
#include <wlr/types/wlr_buffer.h>

G_BEGIN_DECLS

/* The screen turning, as Android does it: the last frame before an output's
 * transform changes is kept, shown still until the app in front has drawn
 * itself at its new shape, then turned through the angle while the new
 * frame turns in from the old angle and the two cross-fade. */
gboolean    wild_rotate_snapshot  (PhocOutput        *output);
void        wild_rotate_start     (PhocOutput        *output,
                                   gboolean           committed);
gboolean    wild_rotate_active    (PhocOutput        *output);
gboolean    wild_rotate_render    (PhocOutput        *output,
                                   struct wlr_buffer *target);

/* A buffer the size of @output's, and the scene drawn into one off screen
 * (also used by wild-colour.c). */
struct wlr_buffer *wild_output_buffer_new (PhocOutput        *output);
gboolean           wild_render_scene      (PhocOutput        *output,
                                           struct wlr_buffer *buffer);

G_END_DECLS
