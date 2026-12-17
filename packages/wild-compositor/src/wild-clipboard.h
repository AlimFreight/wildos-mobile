/*
 * Copyright (C) 2026 Wild OS contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * Settings > Security and privacy > Show clipboard access: the copied data
 * is handed to apps through a stand-in for the app that copied it, which
 * notes every app other than that one that reads it, in
 * $XDG_RUNTIME_DIR/wildos/clipboard-read (the reader's app id), for the
 * shell to say so.
 */

#pragma once

#include "seat.h"

#include <wlr/types/wlr_data_device.h>

G_BEGIN_DECLS

struct wlr_data_source *wild_clipboard_wrap (PhocSeat *seat, struct wlr_data_source *source);

G_END_DECLS
