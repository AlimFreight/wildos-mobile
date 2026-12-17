/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "cursor.h"
#include "view.h"

#include <glib.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_touch.h>

G_BEGIN_DECLS

/* Each returns TRUE when the event is the compositor's and must not reach
 * any client. Touch hooks run after Phoc has tracked the touch point. */
gboolean    wild_input_touch_down     (PhocCursor                  *cursor,
                                       struct wlr_touch_down_event *event,
                                       double                       lx,
                                       double                       ly);
gboolean    wild_input_touch_motion   (PhocCursor                    *cursor,
                                       struct wlr_touch_motion_event *event,
                                       double                         lx,
                                       double                         ly);
gboolean    wild_input_touch_up       (PhocCursor                *cursor,
                                       struct wlr_touch_up_event *event,
                                       double                     lx,
                                       double                     ly);
gboolean    wild_input_pointer_button (PhocCursor                     *cursor,
                                       struct wlr_pointer_button_event *event);
void        wild_input_pointer_moved  (PhocCursor *cursor, uint32_t time);
gboolean    wild_input_screen_off     (void);
void        wild_input_cancel_edge    (void);

const char *wild_input_send_back      (PhocView *view, gboolean *escape);

G_END_DECLS
