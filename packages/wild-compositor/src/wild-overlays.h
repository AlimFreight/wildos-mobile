/*
 * Copyright (C) 2026 Wild OS contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * Settings > System > Developer options, drawn by the compositor over
 * everything: Pointer location (a cross through every touch and its
 * coordinates) and Show frame rate (frames the screen showed in the last
 * second). Both are debug flags, set over mobi.phosh.Phoc.DebugControl.
 */

#pragma once

#include "render.h"

G_BEGIN_DECLS

void wild_overlays_render        (PhocRenderContext *ctx);
void wild_overlays_touch_moved   (void);

G_END_DECLS
