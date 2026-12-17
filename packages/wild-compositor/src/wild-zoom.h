/*
 * Copyright (C) 2026 Wild OS contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * Magnification (Settings > Accessibility > Magnification): part of the
 * screen drawn larger, through the same off-screen pass as the colour
 * matrix (wild-colour.c). The shell writes the level to
 * $XDG_RUNTIME_DIR/wildos/zoom (1 or no file: off). Two fingers move round
 * the screen while it is magnified, and touches land on what is under them
 * as drawn.
 */

#pragma once

#include "output.h"

#include <glib.h>

G_BEGIN_DECLS

void     wild_zoom_load      (const char *path);
gboolean wild_zoom_active    (void);
/* The part of @output's buffer shown, normalised: x, y, width, height. */
void     wild_zoom_view      (PhocOutput *output, float view[4]);
/* A point in layout coordinates as drawn, to what is under it. */
void     wild_zoom_map       (double *lx, double *ly);
/* Moves the magnified part by a finger's movement in layout coordinates. */
void     wild_zoom_pan       (double dx, double dy);
/* Brings a point (layout coordinates) into view, as typing moves on. */
void     wild_zoom_follow    (double lx, double ly);

G_END_DECLS
