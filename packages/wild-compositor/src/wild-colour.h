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

/* A colour matrix over the whole screen (Night Light, Extra dim, colour
 * inversion), from the shell's $XDG_RUNTIME_DIR/wildos/colour-matrix. */
gboolean     wild_colour_active  (void);
const float *wild_colour_matrix  (void);
gboolean     wild_colour_render  (PhocOutput        *output,
                                  struct wlr_buffer *target);

G_END_DECLS
