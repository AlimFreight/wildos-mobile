/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The screen turning. A transform change through wlr-output-management (the
 * shell's ScreenRotation) used to switch in one frame, with the app still
 * drawn at its old shape until it caught up. Android instead keeps the last
 * frame, waits for the app to lay itself out again, then turns: the old
 * frame turns through the angle, shrinking to fit, and fades, while the new
 * frame turns in from the old angle and grows. This does the same.
 *
 * wlroots' render pass only turns textures in quarter turns, so the turn is
 * drawn with a few lines of GLES straight into the output's buffer. During
 * it the scene goes to an off-screen buffer first, so the new frame can turn
 * too. Two extra screen-sized buffers live only for the length of a turn.
 */

#define G_LOG_DOMAIN "phoc-wild-rotate"

#include "phoc-config.h"

#include "wild-rotate.h"
#include "wild-colour.h"

#include "desktop.h"
#include "render.h"
#include "render-private.h"
#include "server.h"
#include "view.h"

#include <math.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <wlr/render/allocator.h>
#include <wlr/render/egl.h>
#include <wlr/render/gles2.h>
#include <wlr/render/swapchain.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/render/wlr_texture.h>
#include <wlr/util/transform.h>

/* Android's rotation animation runs for about this long. */
#define TURN_MS 320
/* An app that never redraws must not hold the old frame for good. */
#define HOLD_MAX_MS 400
/* Which way a transform's quarter turn goes in the panel's own pixels, with
 * y down: wl_output's transforms count anticlockwise. */
#define TURN_SIGN (-1.0f)

typedef enum {
  STATE_IDLE,
  STATE_HOLD,
  STATE_TURN,
} WildRotateState;

typedef struct {
  GLuint program;
  GLint  pos, size, angle, scale, alpha, tex, colour;
} WildRotateProgram;

static struct {
  WildRotateState     state;
  PhocOutput         *output;
  struct wlr_buffer  *old_buffer;
  struct wlr_texture *old_texture;
  struct wlr_buffer  *live_buffer;
  struct wlr_texture *live_texture;
  int                 quarter_turns;
  gint64              hold_since_us;
  gint64              turn_since_us;
  int                 turn_ms;

  guint               watchdog_id;
  int                 frames;

  gboolean            gl_ready;
  WildRotateProgram   prog_2d;
  WildRotateProgram   prog_ext;
} rot;


static const char *vertex_src =
  "attribute vec2 pos;\n"
  "uniform vec2 size;\n"
  "uniform float angle;\n"
  "uniform float scale;\n"
  "varying vec2 uv;\n"
  "void main() {\n"
  "  vec2 p = pos * size * scale;\n"
  "  float c = cos(angle), s = sin(angle);\n"
  "  p = vec2(c * p.x - s * p.y, s * p.x + c * p.y) + size * 0.5;\n"
  "  gl_Position = vec4(2.0 * p / size - 1.0, 0.0, 1.0);\n"
  "  uv = pos + 0.5;\n"
  "}\n";

static const char *fragment_2d_src =
  "precision mediump float;\n"
  "uniform sampler2D tex;\n"
  "uniform float alpha;\n"
  "uniform mat4 colour;\n"
  "varying vec2 uv;\n"
  "void main() {\n"
  "  vec3 c = clamp((colour * vec4(texture2D(tex, uv).rgb, 1.0)).rgb, 0.0, 1.0);\n"
  "  gl_FragColor = vec4(c, 1.0) * alpha;\n"
  "}\n";

/* Buffers the GPU cannot sample as a plain 2D texture come in as external
 * images. */
static const char *fragment_ext_src =
  "#extension GL_OES_EGL_image_external : require\n"
  "precision mediump float;\n"
  "uniform samplerExternalOES tex;\n"
  "uniform float alpha;\n"
  "uniform mat4 colour;\n"
  "varying vec2 uv;\n"
  "void main() {\n"
  "  vec3 c = clamp((colour * vec4(texture2D(tex, uv).rgb, 1.0)).rgb, 0.0, 1.0);\n"
  "  gl_FragColor = vec4(c, 1.0) * alpha;\n"
  "}\n";


static GLuint
compile (GLenum type, const char *src)
{
  GLuint shader = glCreateShader (type);
  GLint ok = GL_FALSE;

  glShaderSource (shader, 1, &src, NULL);
  glCompileShader (shader);
  glGetShaderiv (shader, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[512] = "";

    glGetShaderInfoLog (shader, sizeof log, NULL, log);
    g_warning ("Rotation shader failed to compile: %s", log);
    glDeleteShader (shader);
    return 0;
  }
  return shader;
}


static gboolean
link_program (WildRotateProgram *prog, const char *fragment_src)
{
  GLuint vs = compile (GL_VERTEX_SHADER, vertex_src);
  GLuint fs = compile (GL_FRAGMENT_SHADER, fragment_src);
  GLint ok = GL_FALSE;

  if (!vs || !fs) {
    glDeleteShader (vs);
    glDeleteShader (fs);
    return FALSE;
  }

  prog->program = glCreateProgram ();
  glAttachShader (prog->program, vs);
  glAttachShader (prog->program, fs);
  glLinkProgram (prog->program);
  glDetachShader (prog->program, vs);
  glDetachShader (prog->program, fs);
  glDeleteShader (vs);
  glDeleteShader (fs);
  glGetProgramiv (prog->program, GL_LINK_STATUS, &ok);
  if (!ok) {
    g_warning ("Rotation shader failed to link");
    glDeleteProgram (prog->program);
    prog->program = 0;
    return FALSE;
  }

  prog->pos = glGetAttribLocation (prog->program, "pos");
  prog->size = glGetUniformLocation (prog->program, "size");
  prog->angle = glGetUniformLocation (prog->program, "angle");
  prog->scale = glGetUniformLocation (prog->program, "scale");
  prog->alpha = glGetUniformLocation (prog->program, "alpha");
  prog->tex = glGetUniformLocation (prog->program, "tex");
  prog->colour = glGetUniformLocation (prog->program, "colour");
  return TRUE;
}


static gboolean
make_current (struct wlr_renderer *renderer)
{
  struct wlr_egl *egl = wlr_gles2_renderer_get_egl (renderer);

  return eglMakeCurrent (wlr_egl_get_display (egl), EGL_NO_SURFACE, EGL_NO_SURFACE,
                         wlr_egl_get_context (egl));
}


static void
unset_current (struct wlr_renderer *renderer)
{
  struct wlr_egl *egl = wlr_gles2_renderer_get_egl (renderer);

  eglMakeCurrent (wlr_egl_get_display (egl), EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
}


static gboolean
ensure_gl (struct wlr_renderer *renderer)
{
  static gboolean tried;

  if (rot.gl_ready || tried)
    return rot.gl_ready;
  tried = TRUE;

  if (!wlr_renderer_is_gles2 (renderer)) {
    g_message ("Not a GLES2 renderer, the screen turns without animating");
    return FALSE;
  }
  if (!make_current (renderer))
    return FALSE;

  rot.gl_ready = link_program (&rot.prog_2d, fragment_2d_src);
  if (rot.gl_ready && wlr_gles2_renderer_check_ext (renderer, "GL_OES_EGL_image_external"))
    link_program (&rot.prog_ext, fragment_ext_src);

  unset_current (renderer);
  return rot.gl_ready;
}


/* One line per turn, however it ended, so a screen left half turned can be
 * read back from the journal: how long the old frame was held for the app,
 * how long the turn itself ran, and how many frames it drew. A smooth turn
 * draws about one frame per 11 ms (90 Hz). */
static void
log_turn (const char *how)
{
  gint64 now = g_get_monotonic_time ();
  gint64 held = (rot.state == STATE_TURN ? rot.turn_since_us : now) - rot.hold_since_us;
  gint64 turned = rot.state == STATE_TURN ? now - rot.turn_since_us : 0;

  if (rot.state == STATE_IDLE)
    return;
  g_message ("Turn %s: %d quarter(s), held %d ms, turned %d of %d ms, %d frames",
             how, rot.quarter_turns, (int) (held / 1000), (int) (turned / 1000),
             rot.turn_ms, rot.frames);
}


static void
release (void)
{
  g_clear_handle_id (&rot.watchdog_id, g_source_remove);
  g_clear_pointer (&rot.old_texture, wlr_texture_destroy);
  g_clear_pointer (&rot.live_texture, wlr_texture_destroy);
  if (rot.old_buffer)
    wlr_buffer_drop (rot.old_buffer);
  if (rot.live_buffer)
    wlr_buffer_drop (rot.live_buffer);
  rot.old_buffer = NULL;
  rot.live_buffer = NULL;
  rot.state = STATE_IDLE;
  g_clear_weak_pointer (&rot.output);
}


struct wlr_buffer *
wild_output_buffer_new (PhocOutput *output)
{
  PhocRenderer *renderer = phoc_server_get_renderer (phoc_server_get_default ());
  struct wlr_output *wlr_output = output->wlr_output;

  if (!wlr_output->swapchain)
    return NULL;

  return wlr_allocator_create_buffer (phoc_renderer_get_wlr_allocator (renderer),
                                      wlr_output->width, wlr_output->height,
                                      &wlr_output->swapchain->format);
}


/* The scene, as the output would show it now, into @buffer. */
gboolean
wild_render_scene (PhocOutput *output, struct wlr_buffer *buffer)
{
  PhocRenderer *renderer = phoc_server_get_renderer (phoc_server_get_default ());
  struct wlr_renderer *wlr_renderer = phoc_renderer_get_wlr_renderer (renderer);
  struct wlr_render_pass *pass;
  pixman_region32_t damage;
  PhocRenderContext ctx;
  int width, height;

  pass = wlr_renderer_begin_buffer_pass (wlr_renderer, buffer, NULL);
  if (!pass)
    return FALSE;

  wlr_output_transformed_resolution (output->wlr_output, &width, &height);
  pixman_region32_init_rect (&damage, 0, 0, width, height);
  ctx = (PhocRenderContext) {
    .output = output,
    .damage = &damage,
    .alpha = 1.0,
    .render_pass = pass,
  };
  phoc_renderer_render_output (renderer, output, &ctx);
  pixman_region32_fini (&damage);

  return wlr_render_pass_submit (pass);
}


/**
 * wild_rotate_snapshot:
 * @output: The output about to change its transform
 *
 * Keeps the frame the output shows now. Call before committing the new
 * transform; [func@wild_rotate_start] follows the commit.
 *
 * Returns: Whether a snapshot was taken
 */
gboolean
wild_rotate_snapshot (PhocOutput *output)
{
  PhocRenderer *renderer = phoc_server_get_renderer (phoc_server_get_default ());
  struct wlr_renderer *wlr_renderer = phoc_renderer_get_wlr_renderer (renderer);

  log_turn ("cut short by the next one");
  release ();

  if (!output->wlr_output->enabled || !ensure_gl (wlr_renderer))
    return FALSE;

  rot.old_buffer = wild_output_buffer_new (output);
  if (!rot.old_buffer || !wild_render_scene (output, rot.old_buffer)) {
    release ();
    return FALSE;
  }

  rot.old_texture = wlr_texture_from_buffer (wlr_renderer, rot.old_buffer);
  if (!rot.old_texture) {
    release ();
    return FALSE;
  }

  g_set_weak_pointer (&rot.output, output);
  rot.quarter_turns = output->wlr_output->transform & 3;
  return TRUE;
}


static gboolean
on_watchdog (gpointer data)
{
  gint64 now = g_get_monotonic_time ();
  gint64 limit_us = (HOLD_MAX_MS + rot.turn_ms + 300) * (gint64) 1000;

  if (rot.state == STATE_IDLE || !rot.output) {
    rot.watchdog_id = 0;
    return G_SOURCE_REMOVE;
  }
  if (now - rot.hold_since_us > limit_us) {
    PhocOutput *output = rot.output;

    g_warning ("Turn ran over (%s, %d frames drawn, output %s): ending it",
               rot.state == STATE_HOLD ? "holding" : "turning", rot.frames,
               output->wlr_output->enabled ? "on" : "off");
    log_turn ("ended by the watchdog");
    rot.watchdog_id = 0;
    release ();
    phoc_output_damage_whole (output);
    return G_SOURCE_REMOVE;
  }
  phoc_output_damage_whole (rot.output);
  return G_SOURCE_CONTINUE;
}


/**
 * wild_rotate_start:
 * @output: The output whose transform changed
 * @committed: Whether the new transform was committed
 *
 * Starts the turn from the snapshot, or drops it if the commit failed.
 */
void
wild_rotate_start (PhocOutput *output, gboolean committed)
{
  const char *ms_env;
  int turns;

  if (rot.output != output || !rot.old_texture)
    return;

  turns = ((output->wlr_output->transform & 3) - rot.quarter_turns + 4) % 4;
  if (!committed || turns == 0) {
    release ();
    return;
  }
  rot.quarter_turns = turns;

  ms_env = g_getenv ("WILD_ROTATE_MS");
  rot.turn_ms = ms_env ? CLAMP (atoi (ms_env), 1, 20000) : TURN_MS;
  rot.state = STATE_HOLD;
  rot.hold_since_us = g_get_monotonic_time ();
  rot.frames = 0;
  /* The turn moves on only when the output draws a frame. If frames stop
   * (a failed commit, the output going off) the half-turned frame would
   * stay on screen, so keep asking for frames and end a turn that runs
   * over. */
  g_clear_handle_id (&rot.watchdog_id, g_source_remove);
  rot.watchdog_id = g_timeout_add (16, on_watchdog, NULL);
  g_debug ("Turning %d quarter(s) on %s", turns, output->wlr_output->name);
  phoc_output_damage_whole (output);
}


/**
 * wild_rotate_active:
 * @output: The output
 *
 * Returns: Whether @output is turning, so frames go through
 * [func@wild_rotate_render] and not to direct scanout.
 */
gboolean
wild_rotate_active (PhocOutput *output)
{
  return rot.state != STATE_IDLE && rot.output == output;
}


/* The app in front has drawn itself at the output's new shape. */
static gboolean
app_caught_up (PhocOutput *output)
{
  PhocDesktop *desktop = phoc_server_get_desktop (phoc_server_get_default ());
  GQueue *views = phoc_desktop_get_views (desktop);
  int width, height;

  wlr_output_transformed_resolution (output->wlr_output, &width, &height);
  for (GList *l = views->head; l; l = l->next) {
    PhocView *view = l->data;

    if (!phoc_view_is_mapped (view))
      continue;
    if (view->box.width <= 0 || view->box.height <= 0)
      return FALSE;
    return (view->box.width > view->box.height) == (width > height);
  }
  return TRUE;
}


static float
ease_in_out (float t)
{
  return t < 0.5f ? 4.0f * t * t * t : 1.0f - powf (-2.0f * t + 2.0f, 3.0f) / 2.0f;
}


static void
draw (WildRotateProgram *prog2d, struct wlr_texture *texture, int width, int height,
      float angle, float scale, float alpha)
{
  static const GLfloat quad[] = { -0.5f, -0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f };
  struct wlr_gles2_texture_attribs attribs;
  WildRotateProgram *prog;

  if (alpha <= 0.0f)
    return;

  wlr_gles2_texture_get_attribs (texture, &attribs);
  prog = attribs.target == GL_TEXTURE_EXTERNAL_OES ? &rot.prog_ext : prog2d;
  if (!prog->program)
    return;

  glUseProgram (prog->program);
  glActiveTexture (GL_TEXTURE0);
  glBindTexture (attribs.target, attribs.tex);
  glTexParameteri (attribs.target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri (attribs.target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glUniform1i (prog->tex, 0);
  glUniform2f (prog->size, width, height);
  glUniform1f (prog->angle, angle);
  glUniform1f (prog->scale, scale);
  glUniform1f (prog->alpha, alpha);
  /* Night Light and the rest stay on while the screen turns. */
  glUniformMatrix4fv (prog->colour, 1, GL_FALSE, wild_colour_matrix ());
  glVertexAttribPointer (prog->pos, 2, GL_FLOAT, GL_FALSE, 0, quad);
  glEnableVertexAttribArray (prog->pos);
  glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
  glDisableVertexAttribArray (prog->pos);
  glBindTexture (attribs.target, 0);
}


/**
 * wild_rotate_render:
 * @output: The turning output
 * @target: The buffer the output shows next
 *
 * Draws this frame of the turn into @target and asks for the next frame.
 *
 * Returns: Whether @target was drawn. %FALSE means draw the frame as usual.
 */
gboolean
wild_rotate_render (PhocOutput *output, struct wlr_buffer *target)
{
  PhocRenderer *renderer = phoc_server_get_renderer (phoc_server_get_default ());
  struct wlr_renderer *wlr_renderer = phoc_renderer_get_wlr_renderer (renderer);
  int width = output->wlr_output->width, height = output->wlr_output->height;
  float t = 0.0f, e, fit, turn;
  gint64 now = g_get_monotonic_time ();
  GLuint fbo;

  if (!wild_rotate_active (output))
    return FALSE;

  if (rot.state == STATE_HOLD &&
      (app_caught_up (output) || now - rot.hold_since_us > HOLD_MAX_MS * 1000)) {
    rot.state = STATE_TURN;
    rot.turn_since_us = now;
  }

  if (rot.state == STATE_TURN) {
    t = (now - rot.turn_since_us) / (rot.turn_ms * 1000.0f);
    if (t >= 1.0f) {
      log_turn ("done");
      release ();
      phoc_output_damage_whole (output);
      return FALSE;
    }

    if (!rot.live_buffer)
      rot.live_buffer = wild_output_buffer_new (output);
    if (!rot.live_buffer || !wild_render_scene (output, rot.live_buffer)) {
      log_turn ("dropped, the scene did not render");
      release ();
      return FALSE;
    }
    if (!rot.live_texture)
      rot.live_texture = wlr_texture_from_buffer (wlr_renderer, rot.live_buffer);
    if (!rot.live_texture) {
      log_turn ("dropped, no texture for the scene");
      release ();
      return FALSE;
    }
  }

  fbo = wlr_gles2_renderer_get_buffer_fbo (wlr_renderer, target);
  if (!fbo || !make_current (wlr_renderer)) {
    log_turn ("dropped, no framebuffer");
    release ();
    return FALSE;
  }

  glBindFramebuffer (GL_FRAMEBUFFER, fbo);
  glViewport (0, 0, width, height);
  glDisable (GL_SCISSOR_TEST);
  glClearColor (0.0f, 0.0f, 0.0f, 1.0f);
  glClear (GL_COLOR_BUFFER_BIT);
  glEnable (GL_BLEND);
  glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

  /* Three quarter turns one way are one the other way, and the shorter way
   * round is the one a person turning the phone expects. A quarter turn
   * swaps the long and short sides, so each frame shrinks by their ratio
   * while it lies across the other. */
  turn = rot.quarter_turns == 3 ? -1.0f : (float) rot.quarter_turns;
  turn *= TURN_SIGN * (float) G_PI_2;
  fit = rot.quarter_turns % 2 ? MIN (width, height) / (float) MAX (width, height) : 1.0f;

  e = ease_in_out (CLAMP (t, 0.0f, 1.0f));
  if (rot.state == STATE_TURN)
    draw (&rot.prog_2d, rot.live_texture, width, height,
          turn * (e - 1.0f), fit + (1.0f - fit) * e, e);
  draw (&rot.prog_2d, rot.old_texture, width, height,
        turn * e, 1.0f + (fit - 1.0f) * e, 1.0f - e);

  glDisable (GL_BLEND);
  glBindFramebuffer (GL_FRAMEBUFFER, 0);
  glUseProgram (0);
  glFlush ();
  unset_current (wlr_renderer);

  rot.frames++;
  phoc_output_damage_whole (output);
  return TRUE;
}
