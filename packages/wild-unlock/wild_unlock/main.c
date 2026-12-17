/*
 * wild-unlock: the Wild OS disk unlock screen.
 *
 * Runs in the initramfs as a cryptsetup keyscript and prints the PIN on
 * stdout. Built on buffybox's shared display, input and terminal code (the
 * code behind unl0kr); only the screen itself is ours.
 *
 * It is the lock screen's PIN pad (wild-shell's LockScreen.qml and
 * PinPad.qml, "PIN entry" board): the blurred wallpaper, the lock tile,
 * "Enter PIN", six diamonds and the 76pt glass keypad, at the same sizes and
 * places, so the PIN typed at start looks like the one typed at the lock
 * screen and is the only one asked for. Sizes are the board's points on a
 * 390 pt wide phone, scaled to the screen.
 *
 * It opens on the start-up logo Plymouth was showing and fades to the pad,
 * and on the right PIN fades back to the logo and hands the display to
 * Plymouth before it exits, so the screen never goes black in between
 * (docs/architecture.md, "Boot and unlock").
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "../shared/backends.h"
#include "../shared/display.h"
#include "../shared/force_feedback.h"
#include "../shared/indev.h"
#include "../shared/log.h"
#include "../shared/terminal.h"

#include "lvgl/lvgl.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/reboot.h>
#include <sys/wait.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xkbcommon/xkbcommon.h>

#ifndef LV_LABEL_LONG_MODE_WRAP
#define LV_LABEL_LONG_MODE_WRAP LV_LABEL_LONG_WRAP
#endif

#define DESIGN_WIDTH 390.0f
#define DEFAULT_PIN_LENGTH 6
#define MAX_DOTS 12
#define MAX_PIN 64

#ifndef WILD_UNLOCK_DATADIR
#define WILD_UNLOCK_DATADIR "/usr/share/wild-unlock"
#endif
/* The logo and the wallpaper, from wildos-mobile-branding. */
#ifndef WILD_BOOT_DATADIR
#define WILD_BOOT_DATADIR "/usr/share/wildos/boot"
#endif
#define PLYMOUTH "/usr/bin/plymouth"

extern char **environ;

/* Theme.qml and the lock screen's colours. */
#define COLOR_ACCENT 0x8faaff
#define COLOR_WARNING 0xff9f8f
#define COLOR_KEY_LIT_TEXT 0x141618
#define COLOR_SUBTITLE 0xe8ecf8

/* Normal start: the lock screen's own words. On first start the data
 * partition setup reuses this screen to choose a PIN, with --title,
 * --subtitle and --retry-text (docs/updates.md). */
static const char *TITLE = NULL;
static bool title_given = false;
static const char *SUBTITLE = NULL;
static const char *RETRY_TEXT = NULL;
static const char *SUBTITLE_EMERGENCY =
    "Emergency calls work once the phone has started. Enter your PIN to start it.";

static float s = 1.0f;          /* device pixels per design point */
static int32_t hor, ver;
static int pin_length = DEFAULT_PIN_LENGTH;
static int dot_count = DEFAULT_PIN_LENGTH;
static bool retry = false;
/* What the lock is (Settings > Security > Screen lock, kept in the data
 * partition's LUKS2 header): pin, password or pattern. */
static const char *mode = "pin";
static bool is_mode(const char *m) { return strcmp(mode, m) == 0; }

static lv_obj_t *pin_field;     /* hidden; holds the digits */
static lv_obj_t *message;
static lv_obj_t *subtitle;
static lv_obj_t *dot_row;
static lv_obj_t *dot_ring[MAX_DOTS];
static lv_obj_t *dot_fill[MAX_DOTS];
static bool dot_filled[MAX_DOTS];
static lv_obj_t *ok_key;
static lv_obj_t *cover;         /* black with the logo, over everything */
static lv_obj_t *cover_logo;
static lv_timer_t *clear_timer;

static bool submitted = false;
static bool leaving = false;
static volatile sig_atomic_t stop_requested = 0;

static int u(float design_pt) {
    int v = (int)lroundf(design_pt * s);
    return v < 1 ? 1 : v;
}

static lv_opa_t opa(float alpha) {
    return (lv_opa_t)lroundf(alpha * 255.0f);
}

static void on_signal(int signum) {
    LV_UNUSED(signum);
    stop_requested = 1;
}

static void power_off(void) {
    bbx_terminal_reset_current_terminal();
    sync();
    reboot(RB_POWER_OFF);
}

/* Read a whole file into memory; the buffer is kept for the program's life. */
static void *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        bbx_log(BBX_LOG_LEVEL_WARNING, "cannot open %s: %s", path, strerror(errno));
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *buf = n > 0 ? malloc((size_t)n) : NULL;
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(buf);
        return NULL;
    }
    fclose(f);
    *size = (size_t)n;
    return buf;
}

static const lv_font_t *font(const char *file, float design_size) {
    char path[256];
    size_t size = 0;
    snprintf(path, sizeof(path), WILD_UNLOCK_DATADIR "/%s", file);
    void *data = slurp(path, &size);
    if (!data) {
        return LV_FONT_DEFAULT;
    }
    lv_font_t *f = lv_tiny_ttf_create_data(data, size, u(design_size));
    return f ? f : LV_FONT_DEFAULT;
}

static int nearest(const int *widths, size_t n, int width) {
    int best = widths[0];
    for (size_t i = 0; i < n; i++) {
        if (abs(widths[i] - width) < abs(best - width)) {
            best = widths[i];
        }
    }
    return best;
}

/* Our glyphs are rendered for these widths, the nearest is used. */
static const int glyph_widths[] = {440, 720, 1080, 1440};

/* Plymouth picks its frames for a screen this way (wildos-mobile-branding's
 * build-theme.sh), and the logo has to land where Plymouth's does. */
static int boot_asset_width(int width) {
    if (width < 440 * 1.2) {
        return 440;
    }
    if (width < 720 * 1.2) {
        return 720;
    }
    return 1080;
}

/*
 * Images are raw BGRA (straight alpha) with an 8 byte header: width,
 * height, little endian.
 */
static lv_image_dsc_t *raw_image(const char *path) {
    size_t size = 0;
    uint8_t *data = slurp(path, &size);
    if (!data || size < 8) {
        return NULL;
    }
    uint32_t w, h;
    memcpy(&w, data, 4);
    memcpy(&h, data + 4, 4);
    if (size != 8 + (size_t)w * h * 4) {
        bbx_log(BBX_LOG_LEVEL_ERROR, "%s has the wrong size", path);
        return NULL;
    }
    lv_image_dsc_t *dsc = calloc(1, sizeof(*dsc));
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = LV_COLOR_FORMAT_ARGB8888;
    dsc->header.w = w;
    dsc->header.h = h;
    dsc->header.stride = w * 4;
    dsc->data_size = w * h * 4;
    dsc->data = data + 8;
    return dsc;
}

static lv_image_dsc_t *glyph_image(const char *name) {
    char path[256];
    int w = nearest(glyph_widths, sizeof(glyph_widths) / sizeof(glyph_widths[0]), hor);
    snprintf(path, sizeof(path), WILD_UNLOCK_DATADIR "/%s-%d.raw", name, w);
    return raw_image(path);
}

/*
 * The wallpaper comes at an eighth of the screen's size, already blurred and
 * dimmed. Scaled up once here to cover the screen, so drawing it is a copy.
 */
static lv_image_dsc_t *wallpaper_image(void) {
    char path[256];
    snprintf(path, sizeof(path), WILD_BOOT_DATADIR "/unlock-wallpaper-%d.raw", boot_asset_width(hor));
    lv_image_dsc_t *small = raw_image(path);
    if (!small) {
        return NULL;
    }
    const int sw = (int)small->header.w, sh = (int)small->header.h;
    uint8_t *px = malloc((size_t)hor * ver * 4);
    if (!px) {
        return NULL;
    }
    const float k = fmaxf((float)hor / sw, (float)ver / sh);
    const float ox = (sw - hor / k) / 2.0f, oy = (sh - ver / k) / 2.0f;
    const uint8_t *src = small->data;
    for (int y = 0; y < ver; y++) {
        float fy = (y + 0.5f) / k + oy - 0.5f;
        int y0 = (int)floorf(fy);
        float ty = fy - y0;
        int y1 = y0 + 1;
        y0 = y0 < 0 ? 0 : (y0 >= sh ? sh - 1 : y0);
        y1 = y1 < 0 ? 0 : (y1 >= sh ? sh - 1 : y1);
        for (int x = 0; x < hor; x++) {
            float fx = (x + 0.5f) / k + ox - 0.5f;
            int x0 = (int)floorf(fx);
            float tx = fx - x0;
            int x1 = x0 + 1;
            x0 = x0 < 0 ? 0 : (x0 >= sw ? sw - 1 : x0);
            x1 = x1 < 0 ? 0 : (x1 >= sw ? sw - 1 : x1);
            const uint8_t *a = src + ((size_t)y0 * sw + x0) * 4;
            const uint8_t *b = src + ((size_t)y0 * sw + x1) * 4;
            const uint8_t *c = src + ((size_t)y1 * sw + x0) * 4;
            const uint8_t *d = src + ((size_t)y1 * sw + x1) * 4;
            uint8_t *o = px + ((size_t)y * hor + x) * 4;
            for (int ch = 0; ch < 3; ch++) {
                float top = a[ch] + (b[ch] - a[ch]) * tx;
                float bottom = c[ch] + (d[ch] - c[ch]) * tx;
                o[ch] = (uint8_t)lroundf(top + (bottom - top) * ty);
            }
            o[3] = 255;
        }
    }
    lv_image_dsc_t *dsc = calloc(1, sizeof(*dsc));
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = LV_COLOR_FORMAT_ARGB8888;
    dsc->header.w = hor;
    dsc->header.h = ver;
    dsc->header.stride = hor * 4;
    dsc->data_size = (uint32_t)hor * ver * 4;
    dsc->data = px;
    return dsc;
}

static lv_obj_t *plain(lv_obj_t *parent) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

/* Plays an animation of 0..1024 on obj. */
static void animate(void *obj, lv_anim_exec_xcb_t exec, int32_t from, int32_t to,
                    uint32_t ms, uint32_t delay, lv_anim_path_cb_t path,
                    lv_anim_completed_cb_t done) {
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, exec);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_delay(&a, delay);
    lv_anim_set_path_cb(&a, path ? path : lv_anim_path_ease_out);
    if (done) {
        lv_anim_set_completed_cb(&a, done);
    }
    lv_anim_start(&a);
}

/* The cover: v 0 shows the pad, 1024 only the logo. */
static void cover_exec(void *obj, int32_t v) {
    LV_UNUSED(obj);
    lv_opa_t o = (lv_opa_t)(v * 255 / 1024);
    lv_obj_set_style_bg_opa(cover, o, 0);
    if (cover_logo) {
        lv_obj_set_style_image_opa(cover_logo, o, 0);
    }
    if (v == 0) {
        lv_obj_add_flag(cover, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(cover, LV_OBJ_FLAG_HIDDEN);
    }
}

/* Diamonds (PinPad.qml, L1 and L2): a diamond pops in past full size and
 * settles; a deleted digit's diamond shrinks to 0.6 as it fades back to
 * its outline. */
static void dot_size_exec(void *obj, int32_t v) {
    lv_obj_set_size(obj, v, v);
}

static void dot_fade_exec(void *obj, int32_t v) {
    int i = (int)(intptr_t)lv_obj_get_user_data(obj);
    lv_obj_set_style_bg_opa(obj, (lv_opa_t)v, 0);
    lv_obj_set_style_border_opa(dot_ring[i], (lv_opa_t)(opa(0.55f) * (255 - v) / 255), 0);
}

static void update_dots(void) {
    int n = (int)strlen(lv_textarea_get_text(pin_field));
    int full = u(14);
    for (int i = 0; i < dot_count; i++) {
        bool filled = i < n;
        if (filled == dot_filled[i]) {
            continue;
        }
        dot_filled[i] = filled;
        lv_anim_delete(dot_fill[i], NULL);
        if (filled) {
            animate(dot_fill[i], dot_size_exec, 0, full, 180, 0, lv_anim_path_overshoot, NULL);
            animate(dot_fill[i], dot_fade_exec, 0, 255, 120, 0, lv_anim_path_ease_out, NULL);
        } else {
            animate(dot_fill[i], dot_size_exec, full, full * 6 / 10, 150, 0, lv_anim_path_ease_out, NULL);
            animate(dot_fill[i], dot_fade_exec, 255, 0, 150, 0, lv_anim_path_ease_out, NULL);
        }
    }
}

/* L4: three swings of 10 points, dying away over 420 ms. */
static void shake_exec(void *obj, int32_t t) {
    static const struct { int32_t at; float x; } keys[] = {
        {0, 0}, {50, 10}, {125, -8}, {200, 6}, {275, -3.5f}, {335, 1.5f}, {420, 0},
    };
    float x = 0;
    for (size_t i = 1; i < sizeof(keys) / sizeof(keys[0]); i++) {
        if (t <= keys[i].at) {
            float p = (float)(t - keys[i - 1].at) / (keys[i].at - keys[i - 1].at);
            x = keys[i - 1].x + (keys[i].x - keys[i - 1].x) * p;
            break;
        }
    }
    lv_obj_set_style_translate_x(obj, (int32_t)lroundf(x * s), 0);
}

static void update_message(void) {
    size_t n = strlen(lv_textarea_get_text(pin_field));
    if (retry && !title_given) {
        lv_label_set_text(message, n > 0 ? "Try again"
                          : is_mode("password") ? "Wrong password"
                          : is_mode("pattern") ? "Wrong pattern" : "Wrong PIN");
    }
    if (!ok_key) {
        return;
    }
    if (n >= 4) {
        lv_obj_remove_flag(ok_key, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(ok_key, LV_OBJ_FLAG_HIDDEN);
    }
}

static void run_plymouth(const char *arg0, const char *arg1) {
    if (access(PLYMOUTH, X_OK) != 0) {
        return;
    }
    char *argv[] = {(char *)PLYMOUTH, (char *)arg0, (char *)arg1, NULL};
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    /* Our stdout is cryptsetup's PIN pipe: nothing else may reach it. */
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    pid_t pid;
    if (posix_spawn(&pid, PLYMOUTH, &actions, NULL, argv, environ) == 0) {
        waitpid(pid, NULL, 0);
    }
    posix_spawn_file_actions_destroy(&actions);
}

/* Gives up the display without closing it: our last frame stays on screen
 * until Plymouth takes over and draws its own, which is the same picture. */
static void drop_drm_master(void) {
    DIR *dir = opendir("/proc/self/fd");
    if (!dir) {
        return;
    }
    struct dirent *e;
    while ((e = readdir(dir)) != NULL) {
        char link[64], target[64];
        snprintf(link, sizeof(link), "/proc/self/fd/%s", e->d_name);
        ssize_t n = readlink(link, target, sizeof(target) - 1);
        if (n <= 0) {
            continue;
        }
        target[n] = '\0';
        if (strncmp(target, "/dev/dri/card", 13) == 0) {
            drmDropMaster(atoi(e->d_name));
        }
    }
    closedir(dir);
}

static void hand_over(bool unlocked) {
    lv_refr_now(lv_display_get_default());
    /* Let the last page flip land before letting go of the display. */
    usleep(50 * 1000);
    drop_drm_master();
    if (unlocked) {
        /* Starts Plymouth's loading phase from the logo we are showing. */
        run_plymouth("update", "--status=wild-unlock");
    }
    run_plymouth("reactivate", NULL);
    bbx_terminal_reset_current_terminal();
    exit(unlocked ? EXIT_SUCCESS : EXIT_FAILURE);
}

static void left_with_pin(lv_anim_t *a) {
    LV_UNUSED(a);
    hand_over(true);
}

static void left_without_pin(lv_anim_t *a) {
    LV_UNUSED(a);
    hand_over(false);
}

/* LockScreen.qml's leave: a moment for the dots' accent flash (L5), then the
 * pad fades into the start-up logo. */
static void leave(bool with_pin) {
    if (leaving) {
        return;
    }
    leaving = true;
    lv_anim_delete(cover, NULL);
    lv_obj_remove_flag(cover, LV_OBJ_FLAG_HIDDEN);
    animate(cover, cover_exec, 0, 1024, 220, with_pin ? 90 : 0, lv_anim_path_ease_in_out,
            with_pin ? left_with_pin : left_without_pin);
}

static void submit(void) {
    if (submitted || leaving) {
        return;
    }
    const char *pin = lv_textarea_get_text(pin_field);
    if (pin[0] == '\0') {
        return;
    }
    submitted = true;
    fputs(pin, stdout);
    fflush(stdout);
    int null = open("/dev/null", O_WRONLY);
    if (null >= 0) {
        dup2(null, STDOUT_FILENO);
        close(null);
    }

    for (int i = 0; i < dot_count; i++) {
        lv_obj_set_style_bg_color(dot_fill[i], lv_color_hex(COLOR_ACCENT), 0);
    }
    leave(true);
}

static void pin_changed(lv_event_t *e) {
    LV_UNUSED(e);
    update_dots();
    update_message();
    /* L6: a PIN of the expected length confirms itself. */
    if (is_mode("pin") && (int)strlen(lv_textarea_get_text(pin_field)) >= pin_length) {
        submit();
    }
}

static void pin_ready(lv_event_t *e) {
    LV_UNUSED(e);
    submit();
}

/* L3: a key lights the moment it is touched, then fades out slowly as a ring
 * grows from it and fades, so fast typing leaves a short trail. v runs 0 to
 * 1024 after the finger lifts. */
static void key_light(lv_obj_t *key, float lit, float ring) {
    lv_obj_set_style_bg_opa(key, opa(0.10f + 0.52f * lit), 0);
    lv_obj_t *label = lv_obj_get_child(key, 0);
    if (label) {
        lv_obj_set_style_text_color(label,
            lv_color_mix(lv_color_hex(COLOR_KEY_LIT_TEXT), lv_color_white(), opa(lit)), 0);
    }
    lv_obj_set_style_outline_pad(key, (int32_t)lroundf(ring * u(16)), 0);
    lv_obj_set_style_outline_opa(key, ring > 0 ? opa(0.45f * (1 - ring)) : LV_OPA_TRANSP, 0);
}

static void key_fade_exec(void *obj, int32_t v) {
    float p = v / 1024.0f;
    key_light(obj, 1 - p, p >= 1 ? 0 : p);
}

static void digit_event(lv_event_t *e) {
    lv_obj_t *key = lv_event_get_target(e);
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        if (submitted) {
            break;
        }
        bbx_force_feedback_play();
        lv_anim_delete(key, key_fade_exec);
        key_light(key, 1, 0);
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        animate(key, key_fade_exec, 0, 1024, 450, 0, lv_anim_path_ease_out, NULL);
        break;
    case LV_EVENT_CLICKED:
        if (!submitted && strlen(lv_textarea_get_text(pin_field)) < MAX_PIN) {
            lv_textarea_add_text(pin_field, lv_event_get_user_data(e));
        }
        break;
    default:
        break;
    }
}

static void clear_step(lv_timer_t *t) {
    LV_UNUSED(t);
    if (lv_textarea_get_text(pin_field)[0] == '\0') {
        lv_timer_pause(clear_timer);
        return;
    }
    lv_textarea_delete_char(pin_field);
}

/* Backspace; held, it clears the dots right to left, 25 ms apart (L2). */
static void delete_event(lv_event_t *e) {
    lv_obj_t *key = lv_event_get_target(e);
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        lv_obj_set_style_image_opa(lv_obj_get_child(key, 0), opa(0.6f), 0);
        if (lv_textarea_get_text(pin_field)[0] != '\0') {
            bbx_force_feedback_play();
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        lv_obj_set_style_image_opa(lv_obj_get_child(key, 0), LV_OPA_COVER, 0);
        lv_timer_pause(clear_timer);
        break;
    case LV_EVENT_SHORT_CLICKED:
        if (!submitted) {
            lv_textarea_delete_char(pin_field);
        }
        break;
    case LV_EVENT_LONG_PRESSED:
        if (!submitted) {
            lv_timer_resume(clear_timer);
        }
        break;
    default:
        break;
    }
}

static void ok_event(lv_event_t *e) {
    lv_obj_t *label = lv_obj_get_child(lv_event_get_target(e), 0);
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        lv_obj_set_style_text_opa(label, opa(0.6f), 0);
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        lv_obj_set_style_text_opa(label, LV_OPA_COVER, 0);
        break;
    case LV_EVENT_CLICKED:
        submit();
        break;
    default:
        break;
    }
}

static void emergency_pressed(lv_event_t *e) {
    LV_UNUSED(e);
    lv_label_set_text(subtitle, SUBTITLE_EMERGENCY);
    lv_obj_set_style_text_color(subtitle, lv_color_hex(COLOR_SUBTITLE), 0);
    lv_obj_set_style_text_opa(subtitle, opa(0.72f), 0);
    lv_obj_remove_flag(subtitle, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *text(lv_obj_t *parent, const char *str, const lv_font_t *f) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, str);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    return l;
}

/* A transparent button cell of the keypad grid. */
static lv_obj_t *cell_button(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h) {
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    return b;
}

static void start_shake(void);

/* Pattern: nine points in a 3 x 3 grid; a finger drawn through four or
 * more gives their numbers, 1 to 9 row by row, as the key. */
#define PATTERN_POINTS 9
static lv_obj_t *pattern_area;
static lv_obj_t *pattern_dot[PATTERN_POINTS];
static lv_obj_t *pattern_line;
static lv_point_precise_t pattern_line_points[PATTERN_POINTS + 1];
static int pattern_seq[PATTERN_POINTS];
static int pattern_len = 0;
static int32_t pattern_step, pattern_radius;

static void pattern_point_xy(int i, int32_t *x, int32_t *y) {
    *x = pattern_step / 2 + (i % 3) * pattern_step;
    *y = pattern_step / 2 + (i / 3) * pattern_step;
}

static void pattern_redraw(lv_point_t *finger) {
    int n = 0;
    for (int i = 0; i < pattern_len; i++) {
        int32_t x, y;
        pattern_point_xy(pattern_seq[i], &x, &y);
        pattern_line_points[n].x = x;
        pattern_line_points[n].y = y;
        n++;
    }
    if (finger && pattern_len > 0 && n < PATTERN_POINTS + 1) {
        pattern_line_points[n].x = finger->x;
        pattern_line_points[n].y = finger->y;
        n++;
    }
    lv_line_set_points(pattern_line, pattern_line_points, n);
    for (int i = 0; i < PATTERN_POINTS; i++) {
        bool on = false;
        for (int j = 0; j < pattern_len; j++) {
            on = on || pattern_seq[j] == i;
        }
        lv_obj_set_style_bg_color(pattern_dot[i], on ? lv_color_hex(COLOR_ACCENT) : lv_color_white(), 0);
        lv_obj_set_style_bg_opa(pattern_dot[i], on ? LV_OPA_COVER : opa(0.55f), 0);
    }
}

static void pattern_event(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    if (!indev || submitted || leaving) {
        return;
    }
    if (code == LV_EVENT_PRESSED) {
        pattern_len = 0;
    }
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        lv_point_t p;
        lv_area_t a;
        lv_indev_get_point(indev, &p);
        lv_obj_get_coords(pattern_area, &a);
        p.x -= a.x1;
        p.y -= a.y1;
        for (int i = 0; i < PATTERN_POINTS; i++) {
            int32_t x, y;
            pattern_point_xy(i, &x, &y);
            bool used = false;
            for (int j = 0; j < pattern_len; j++) {
                used = used || pattern_seq[j] == i;
            }
            if (!used && (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y) <= pattern_radius * pattern_radius) {
                pattern_seq[pattern_len++] = i;
                bbx_force_feedback_play();
            }
        }
        pattern_redraw(&p);
    } else if (code == LV_EVENT_RELEASED) {
        char key[PATTERN_POINTS + 1];
        for (int i = 0; i < pattern_len; i++) {
            key[i] = (char)('1' + pattern_seq[i]);
        }
        key[pattern_len] = '\0';
        if (pattern_len >= 4) {
            lv_textarea_set_text(pin_field, key);
            pattern_redraw(NULL);
            submit();
        } else {
            pattern_len = 0;
            pattern_redraw(NULL);
            if (key[0]) {
                start_shake();
            }
        }
    }
}

static void build_pattern(lv_obj_t *scr, int32_t top) {
    const int32_t size = u(282);
    pattern_step = size / 3;
    pattern_radius = u(34);
    pattern_area = plain(scr);
    lv_obj_set_size(pattern_area, size, size);
    lv_obj_align(pattern_area, LV_ALIGN_TOP_MID, 0, top);
    lv_obj_add_flag(pattern_area, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pattern_area, pattern_event, LV_EVENT_ALL, NULL);
    pattern_line = lv_line_create(pattern_area);
    lv_obj_set_style_line_width(pattern_line, u(4), 0);
    lv_obj_set_style_line_color(pattern_line, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_set_style_line_rounded(pattern_line, true, 0);
    lv_obj_remove_flag(pattern_line, LV_OBJ_FLAG_CLICKABLE);
    for (int i = 0; i < PATTERN_POINTS; i++) {
        int32_t x, y;
        pattern_point_xy(i, &x, &y);
        pattern_dot[i] = plain(pattern_area);
        lv_obj_set_size(pattern_dot[i], u(14), u(14));
        lv_obj_set_pos(pattern_dot[i], x - u(7), y - u(7));
        lv_obj_set_style_radius(pattern_dot[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_remove_flag(pattern_dot[i], LV_OBJ_FLAG_CLICKABLE);
    }
    pattern_redraw(NULL);
}

static void build_screen(lv_display_t *disp) {
    hor = lv_display_get_horizontal_resolution(disp);
    ver = lv_display_get_vertical_resolution(disp);
    /* Landscape screens (QEMU windows, tablets) keep the sizes of a phone as
     * tall as the screen: the design's phone is 390 by 844. */
    s = hor > ver ? ver / 844.0f : hor / DESIGN_WIDTH;

    const lv_font_t *message_font = font("AlbertSans-550.ttf", 20);
    const lv_font_t *body_font = font("AlbertSans-400.ttf", 15);
    const lv_font_t *digit_font = font("AlbertSans-300.ttf", 30);
    const lv_font_t *button_font = font("AlbertSans-480.ttf", 15);

    lv_obj_t *scr = lv_screen_active();
    lv_obj_remove_style_all(scr);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    /* Under the wallpaper, or instead of it: Theme.bgWallUnder dimmed as the
     * PIN layer dims the wallpaper. */
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x090a0c), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    lv_image_dsc_t *wall = wallpaper_image();
    if (wall) {
        lv_obj_t *img = lv_image_create(scr);
        lv_image_set_src(img, wall);
        lv_obj_set_pos(img, 0, 0);
    }

    /* The lock tile and the message, a column from 112 pt down. */
    const int32_t tile = u(44);
    lv_obj_t *tile_obj = plain(scr);
    lv_obj_set_size(tile_obj, tile, tile);
    lv_obj_align(tile_obj, LV_ALIGN_TOP_MID, 0, u(112));
    lv_obj_set_style_radius(tile_obj, u(14), 0);
    lv_obj_set_style_bg_color(tile_obj, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(tile_obj, opa(0.12f), 0);
    lv_image_dsc_t *lock = glyph_image("lock");
    if (lock) {
        lv_obj_t *img = lv_image_create(tile_obj);
        lv_image_set_src(img, lock);
        lv_obj_center(img);
    }

    if (!TITLE) {
        TITLE = is_mode("password") ? "Enter password" : is_mode("pattern") ? "Draw your pattern" : "Enter PIN";
    }
    message = text(scr, retry && !title_given
                            ? (is_mode("password") ? "Wrong password" : is_mode("pattern") ? "Wrong pattern" : "Wrong PIN")
                            : TITLE, message_font);
    lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(message, hor - u(64));
    lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(message, LV_ALIGN_TOP_MID, 0, u(112) + tile + u(10));

    /* The pad: dots at 218 pt, the keys 34 pt under them. */
    const int32_t pad_top = u(218);
    /* 11 pt squares turned 45 degrees with 2 pt corners (Unlock board). */
    const int32_t dot = u(11);
    const int32_t dot_gap = u(18);
    dot_row = plain(scr);
    if (!is_mode("pin")) {
        lv_obj_add_flag(dot_row, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_size(dot_row, dot_count * dot + (dot_count - 1) * dot_gap, dot);
    lv_obj_align(dot_row, LV_ALIGN_TOP_MID, 0, pad_top);
    lv_obj_add_flag(dot_row, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    for (int i = 0; i < dot_count; i++) {
        lv_obj_t *cell = plain(dot_row);
        lv_obj_set_size(cell, dot, dot);
        lv_obj_set_pos(cell, i * (dot + dot_gap), 0);
        lv_obj_add_flag(cell, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        lv_obj_set_style_transform_rotation(cell, 450, 0);
        lv_obj_set_style_transform_pivot_x(cell, dot / 2, 0);
        lv_obj_set_style_transform_pivot_y(cell, dot / 2, 0);

        dot_ring[i] = plain(cell);
        lv_obj_set_size(dot_ring[i], dot, dot);
        lv_obj_set_style_radius(dot_ring[i], u(2), 0);
        lv_obj_set_style_border_width(dot_ring[i], u(1.5f), 0);
        lv_obj_set_style_border_color(dot_ring[i], lv_color_white(), 0);
        lv_obj_set_style_border_opa(dot_ring[i], opa(0.55f), 0);

        dot_fill[i] = plain(cell);
        lv_obj_set_user_data(dot_fill[i], (void *)(intptr_t)i);
        lv_obj_set_size(dot_fill[i], dot, dot);
        lv_obj_align(dot_fill[i], LV_ALIGN_CENTER, 0, 0);
        lv_obj_set_style_radius(dot_fill[i], u(2), 0);
        lv_obj_set_style_bg_color(dot_fill[i], lv_color_white(), 0);
        lv_obj_set_style_bg_opa(dot_fill[i], LV_OPA_TRANSP, 0);
    }

    /* Keys: 3 x 4 cells of the board's 302 pt grid, rows 76 high and 14
     * apart, each a 76 pt glass key. */
    const int32_t cell_w = u(302.0f / 3);
    const int32_t cell_h = u(76);
    const int32_t row_gap = u(14);
    const int32_t key = u(76);
    const int32_t keys_left = (hor - 3 * cell_w) / 2;
    const int32_t keys_top = pad_top + dot + u(34);
    static const char *labels[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "", "0", "del"};
    for (int i = 0; i < 12 && is_mode("pin"); i++) {
        const int32_t x = keys_left + (i % 3) * cell_w;
        const int32_t y = keys_top + (i / 3) * (cell_h + row_gap);
        if (labels[i][0] == '\0') {
            /* The OK key, once four digits are in: the PIN's length is not
             * known before the disk is open, as on the lock screen when
             * Settings never saved it. */
            ok_key = cell_button(scr, x, y, cell_w, cell_h);
            lv_obj_t *l = text(ok_key, "OK", message_font);
            lv_obj_center(l);
            lv_obj_add_flag(ok_key, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_event_cb(ok_key, ok_event, LV_EVENT_ALL, NULL);
            continue;
        }
        if (strcmp(labels[i], "del") == 0) {
            lv_obj_t *b = cell_button(scr, x, y, cell_w, cell_h);
            lv_image_dsc_t *icon = glyph_image("delete");
            lv_obj_t *img = lv_image_create(b);
            if (icon) {
                lv_image_set_src(img, icon);
            }
            lv_obj_center(img);
            lv_obj_add_event_cb(b, delete_event, LV_EVENT_ALL, NULL);
            continue;
        }
        lv_obj_t *b = lv_button_create(scr);
        lv_obj_remove_style_all(b);
        lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(b, key, key);
        lv_obj_set_pos(b, x + (cell_w - key) / 2, y + (cell_h - key) / 2);
        /* A rounded square, never a circle: 22 pt at this size. */
        lv_obj_set_style_radius(b, u(22), 0);
        lv_obj_set_style_bg_color(b, lv_color_white(), 0);
        lv_obj_set_style_outline_width(b, u(2), 0);
        lv_obj_set_style_outline_color(b, lv_color_white(), 0);
        lv_obj_t *l = text(b, labels[i], digit_font);
        lv_obj_center(l);
        key_light(b, 0, 0);
        lv_obj_add_event_cb(b, digit_event, LV_EVENT_ALL, (void *)labels[i]);
    }

    /* First start's explanation, the emergency note and a mismatch, under
     * the pad so the keys stay where they are on every start. */
    subtitle = text(scr, "", body_font);
    lv_label_set_long_mode(subtitle, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(subtitle, hor - u(64));
    lv_obj_set_style_text_align(subtitle, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(subtitle, u(21) - u(18), 0);
    lv_obj_align(subtitle, LV_ALIGN_TOP_MID, 0, keys_top + 4 * cell_h + 3 * row_gap + u(24));
    if (retry && RETRY_TEXT) {
        lv_label_set_text(subtitle, RETRY_TEXT);
        lv_obj_set_style_text_color(subtitle, lv_color_hex(COLOR_WARNING), 0);
    } else if (SUBTITLE) {
        lv_label_set_text(subtitle, SUBTITLE);
        lv_obj_set_style_text_color(subtitle, lv_color_hex(COLOR_SUBTITLE), 0);
        lv_obj_set_style_text_opa(subtitle, opa(0.72f), 0);
    } else {
        lv_obj_add_flag(subtitle, LV_OBJ_FLAG_HIDDEN);
    }

    /* Emergency, bottom left, 44 pt high and 36 pt up. Nothing on the
     * right: there is no lock face to cancel back to. */
    lv_obj_t *emergency = lv_button_create(scr);
    lv_obj_remove_style_all(emergency);
    lv_obj_set_size(emergency, LV_SIZE_CONTENT, u(44));
    lv_obj_set_style_pad_hor(emergency, u(10), 0);
    lv_obj_align(emergency, LV_ALIGN_BOTTOM_LEFT, u(34), -u(36));
    lv_obj_t *el = text(emergency, "Emergency", button_font);
    lv_obj_set_style_text_color(el, lv_color_hex(COLOR_WARNING), 0);
    lv_obj_center(el);
    lv_obj_add_event_cb(emergency, emergency_pressed, LV_EVENT_CLICKED, NULL);

    /* The digits live in an invisible text area so a hardware keyboard works
     * the same as the keypad. A password is typed into it, shown, with the
     * on-screen keyboard under it. */
    pin_field = lv_textarea_create(scr);
    lv_textarea_set_one_line(pin_field, true);
    lv_textarea_set_max_length(pin_field, MAX_PIN);
    if (is_mode("password")) {
        lv_textarea_set_password_mode(pin_field, true);
        lv_obj_set_width(pin_field, hor - u(64));
        lv_obj_align(pin_field, LV_ALIGN_TOP_MID, 0, pad_top - u(20));
        lv_obj_set_style_text_font(pin_field, message_font, 0);
        lv_obj_set_style_text_color(pin_field, lv_color_white(), 0);
        lv_obj_set_style_bg_color(pin_field, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(pin_field, opa(0.12f), 0);
        lv_obj_set_style_border_width(pin_field, 0, 0);
        lv_obj_set_style_radius(pin_field, u(14), 0);
        lv_obj_set_style_pad_all(pin_field, u(14), 0);
        lv_obj_t *kb = lv_keyboard_create(scr);
        lv_keyboard_set_textarea(kb, pin_field);
        lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
        lv_obj_set_size(kb, hor, ver * 2 / 5);
        lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    } else {
        lv_obj_add_flag(pin_field, LV_OBJ_FLAG_HIDDEN);
        lv_textarea_set_accepted_chars(pin_field, "0123456789");
    }
    if (is_mode("pattern")) {
        build_pattern(scr, pad_top - u(24));
    }
    lv_obj_add_event_cb(pin_field, pin_changed, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(pin_field, pin_ready, LV_EVENT_READY, NULL);
    lv_group_add_obj(keyboard_input_group, pin_field);
    lv_group_focus_obj(pin_field);
    lv_obj_add_state(pin_field, LV_STATE_FOCUSED);

    clear_timer = lv_timer_create(clear_step, 25, NULL);
    lv_timer_pause(clear_timer);

    /* The start-up logo, as Plymouth placed it, on black over everything. */
    cover = plain(scr);
    lv_obj_set_size(cover, hor, ver);
    lv_obj_set_pos(cover, 0, 0);
    lv_obj_set_style_bg_color(cover, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
    char path[256];
    const int logo_w = boot_asset_width(hor);
    snprintf(path, sizeof(path), WILD_BOOT_DATADIR "/logo-%d.raw", logo_w);
    lv_image_dsc_t *logo = raw_image(path);
    snprintf(path, sizeof(path), WILD_BOOT_DATADIR "/logo-%d.pos", logo_w);
    FILE *pos = fopen(path, "r");
    int lx, ly;
    if (logo && pos && fscanf(pos, "%d %d", &lx, &ly) == 2) {
        cover_logo = lv_image_create(cover);
        lv_image_set_src(cover_logo, logo);
        /* Plymouth centres its frames on a wider screen. */
        lv_obj_set_pos(cover_logo, lx + (int)floorf((hor - logo_w) / 2.0f), ly);
    }
    if (pos) {
        fclose(pos);
    }

    update_dots();
    update_message();
}

static void start_shake(void) {
    bbx_force_feedback_play();
    animate(dot_row, shake_exec, 0, 420, 420, 250, lv_anim_path_linear, NULL);
}

static void usage(void) {
    fputs("Usage: wild-unlock [--retry] [--length N] [--mode pin|password|pattern] [--title T] [--subtitle T]\n"
          "                   [--retry-text T] [--verbose]\n", stderr);
}

int main(int argc, char *argv[]) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--retry") == 0) {
            retry = true;
        } else if (strcmp(argv[i], "--length") == 0 && i + 1 < argc) {
            pin_length = atoi(argv[++i]);
            if (pin_length < 1 || pin_length > MAX_PIN) {
                pin_length = DEFAULT_PIN_LENGTH;
            }
        } else if (strcmp(argv[i], "--title") == 0 && i + 1 < argc) {
            TITLE = argv[++i];
            title_given = true;
        } else if (strcmp(argv[i], "--subtitle") == 0 && i + 1 < argc) {
            SUBTITLE = argv[++i];
        } else if (strcmp(argv[i], "--retry-text") == 0 && i + 1 < argc) {
            RETRY_TEXT = argv[++i];
        } else if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            mode = argv[++i];
            if (!is_mode("pin") && !is_mode("password") && !is_mode("pattern")) {
                mode = "pin";
            }
        } else if (strcmp(argv[i], "--verbose") == 0) {
            bbx_log_set_level(BBX_LOG_LEVEL_VERBOSE);
        } else {
            usage();
            return EXIT_FAILURE;
        }
    }
    dot_count = pin_length < MAX_DOTS ? pin_length : MAX_DOTS;

    bbx_terminal_prepare_current_terminal(true, true);
    /* SIGTERM (the bench's unlock script, QEMU's) hands the display back
     * like a PIN would, rather than leaving the screen black. */
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = on_signal;
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);

    lv_init();
    lv_log_register_print_cb(bbx_log_print_cb);

    bbx_display_config_t display_config = {0};
    lv_display_t *disp = bbx_display_create(BBX_BACKENDS_BACKEND_DRM, &display_config);
    if (!disp) {
        disp = bbx_display_create(BBX_BACKENDS_BACKEND_FBDEV, &display_config);
    }
    if (!disp) {
        bbx_log(BBX_LOG_LEVEL_ERROR, "no display");
        bbx_terminal_reset_current_terminal();
        return EXIT_FAILURE;
    }

    int fd_epoll = epoll_create1(EPOLL_CLOEXEC);
    if (fd_epoll == -1) {
        bbx_terminal_reset_current_terminal();
        return EXIT_FAILURE;
    }

    static struct xkb_rule_names keymap = {0};
    struct bbx_indev_opts input = {
        .keymap = &keymap,
        .keyboard = 1,
        .pointer = 1,
        .touchscreen = 1,
        .force_feedback = 1,
    };
    if (bbx_indev_init(fd_epoll, &input) == 0) {
        bbx_terminal_reset_current_terminal();
        return EXIT_FAILURE;
    }
    bbx_indev_set_key_power_cb(power_off);

    build_screen(disp);
    /* The first frame is the logo Plymouth was showing; the pad fades in. */
    lv_refr_now(disp);
    animate(cover, cover_exec, 1024, 0, 250, 0, lv_anim_path_ease_out, NULL);
    if (retry) {
        start_shake();
    }

    while (1) {
        if (stop_requested) {
            stop_requested = 0;
            leave(false);
        }
        uint32_t wait = lv_timer_handler();
        struct epoll_event event;
        int r = epoll_wait(fd_epoll, &event, 1, (int)wait);
        if (r > 0) {
            __extension__ void (*handler)() = event.data.ptr;
            handler();
        } else if (r < 0 && errno != EINTR) {
            bbx_terminal_reset_current_terminal();
            return EXIT_FAILURE;
        }
    }
}
