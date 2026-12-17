/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "output.h"

#include <glib.h>
#include <pixman.h>
#include <wlr/render/pass.h>
#include <wlr/types/wlr_output.h>

G_BEGIN_DECLS

/* The session's first frames (WILD_COMPOSITOR_BOOT_IMAGE_DIR set): until
 * the shell's start-up window maps, every output shows the frame the boot
 * splash ended on instead of black. */
gboolean    wild_boot_active        (void);
void        wild_boot_first_frame   (PhocOutput              *output,
                                     struct wlr_output_state *pending);
gboolean    wild_boot_render        (PhocOutput              *output,
                                     struct wlr_render_pass  *pass,
                                     const pixman_region32_t *clip);
void        wild_boot_layer_mapped  (const char              *namespace);

G_END_DECLS
