/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A colour matrix over the whole screen: Night Light (less blue), Extra dim
 * and colour inversion. The panel's display controller offers no gamma or
 * colour transform on gs101, so while a matrix is set each frame is drawn
 * off-screen first and then onto the output's buffer through it, with a
 * few lines of GLES as wild-rotate.c turns the screen.
 *
 * The shell works the matrix out (Night Light's schedule and strength, the
 * accessibility settings) and writes it to $XDG_RUNTIME_DIR/wildos/
 * colour-matrix as three rows of four numbers, each output channel as a mix
 * of red, green and blue plus an offset. No file, or the identity, means no
 * pass at all, so the screen scans out directly as before.
 */

#define G_LOG_DOMAIN "phoc-wild-colour"

#include "phoc-config.h"

#include "wild-colour.h"
#include "wild-rotate.h"
#include "wild-zoom.h"

#include "desktop.h"
#include "render.h"
#include "render-private.h"
#include "server.h"

#include <gio/gio.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <wlr/render/egl.h>
#include <wlr/render/gles2.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/render/wlr_texture.h>

static struct {
  gboolean            active;
  float               matrix[16];   /* column-major, for glUniformMatrix4fv */
  GFileMonitor       *monitor;
  char               *path;

  PhocOutput         *output;
  struct wlr_buffer  *buffer;
  struct wlr_texture *texture;
  int                 width, height;

  gboolean            gl_tried, gl_ready;
  GLuint              program, program_ext;
} col;


static const char *vertex_src =
  "attribute vec2 pos;\n"
  "varying vec2 uv;\n"
  "void main() {\n"
  "  gl_Position = vec4(pos * 2.0, 0.0, 1.0);\n"
  "  uv = pos + 0.5;\n"
  "}\n";

static const char *fragment_2d_src =
  "precision mediump float;\n"
  "uniform sampler2D tex;\n"
  "uniform mat4 colour;\n"
  "uniform vec4 view;\n"
  "varying vec2 uv;\n"
  "void main() {\n"
  "  vec3 c = (colour * vec4(texture2D(tex, view.xy + uv * view.zw).rgb, 1.0)).rgb;\n"
  "  gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);\n"
  "}\n";

static const char *fragment_ext_src =
  "#extension GL_OES_EGL_image_external : require\n"
  "precision mediump float;\n"
  "uniform samplerExternalOES tex;\n"
  "uniform mat4 colour;\n"
  "uniform vec4 view;\n"
  "varying vec2 uv;\n"
  "void main() {\n"
  "  vec3 c = (colour * vec4(texture2D(tex, view.xy + uv * view.zw).rgb, 1.0)).rgb;\n"
  "  gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);\n"
  "}\n";


static void
set_identity (void)
{
  memset (col.matrix, 0, sizeof col.matrix);
  col.matrix[0] = col.matrix[5] = col.matrix[10] = col.matrix[15] = 1.0f;
}


static void
damage_all_outputs (void)
{
  PhocDesktop *desktop = phoc_server_get_desktop (phoc_server_get_default ());
  PhocOutput *output;

  wl_list_for_each (output, &desktop->outputs, link)
    phoc_output_damage_whole (output);
}


static void
release_buffer (void)
{
  g_clear_pointer (&col.texture, wlr_texture_destroy);
  if (col.buffer)
    wlr_buffer_drop (col.buffer);
  col.buffer = NULL;
  g_clear_weak_pointer (&col.output);
}


/* Reads the shell's matrix; anything unreadable is no matrix at all. */
static void
load (void)
{
  g_autofree char *text = NULL;
  g_auto (GStrv) parts = NULL;
  float m[12];
  int n = 0;
  gboolean identity = TRUE;

  set_identity ();
  col.active = FALSE;

  if (g_file_get_contents (col.path, &text, NULL, NULL)) {
    parts = g_strsplit_set (text, " \t\r\n", -1);
    for (int i = 0; parts[i] && n < 12; i++) {
      char *end = NULL;
      double v;

      if (!*parts[i])
        continue;
      v = g_ascii_strtod (parts[i], &end);
      if (end == parts[i] || *end)
        break;
      m[n++] = (float) v;
    }
  }

  if (n == 12) {
    static const float id[12] = { 1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0 };

    /* Rows of the file into GL's column-major order. */
    for (int row = 0; row < 3; row++) {
      for (int c = 0; c < 4; c++) {
        col.matrix[c * 4 + row] = m[row * 4 + c];
        if (G_APPROX_VALUE (m[row * 4 + c], id[row * 4 + c], 0.0005f) == FALSE)
          identity = FALSE;
      }
    }
    col.active = !identity;
  }

  if (!col.active && !wild_zoom_active ())
    release_buffer ();
  g_debug ("Colour matrix %s", col.active ? "on" : "off");
  damage_all_outputs ();
}


static void
on_changed (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, gpointer data)
{
  g_autofree char *name = g_file_get_basename (file);
  g_autofree char *new_name = other ? g_file_get_basename (other) : NULL;

  /* The shell saves through a temporary file renamed over the old one:
   * a rename reports the temporary name with the real one as @other. */
  /* The shell's magnification level, beside the matrix (wild-zoom.c). */
  if (g_strcmp0 (name, "zoom") == 0 || g_strcmp0 (new_name, "zoom") == 0) {
    g_autofree char *zoom_path = g_build_filename (g_get_user_runtime_dir (), "wildos", "zoom", NULL);
    wild_zoom_load (zoom_path);
    if (!wild_zoom_active () && !col.active)
      release_buffer ();
    return;
  }
  if (g_strcmp0 (name, "colour-matrix") != 0 && g_strcmp0 (new_name, "colour-matrix") != 0)
    return;
  if (event == G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT || event == G_FILE_MONITOR_EVENT_DELETED ||
      event == G_FILE_MONITOR_EVENT_CREATED || event == G_FILE_MONITOR_EVENT_MOVED_IN ||
      event == G_FILE_MONITOR_EVENT_RENAMED)
    load ();
}


/* Starts following the shell's colour matrix, on first use. */
static void
ensure_init (void)
{
  g_autofree char *dir = g_build_filename (g_get_user_runtime_dir (), "wildos", NULL);
  g_autoptr (GFile) gdir = NULL;

  if (col.path)
    return;
  set_identity ();
  g_mkdir_with_parents (dir, 0700);
  col.path = g_build_filename (dir, "colour-matrix", NULL);
  gdir = g_file_new_for_path (dir);
  col.monitor = g_file_monitor_directory (gdir, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
  if (col.monitor)
    g_signal_connect (col.monitor, "changed", G_CALLBACK (on_changed), NULL);
  load ();
  {
    g_autofree char *zoom_path = g_build_filename (dir, "zoom", NULL);
    wild_zoom_load (zoom_path);
  }
}


/**
 * wild_colour_active:
 *
 * Returns: Whether frames go through the colour matrix, so not to direct
 * scanout.
 */
gboolean
wild_colour_active (void)
{
  ensure_init ();
  return col.active || wild_zoom_active ();
}


/**
 * wild_colour_matrix:
 *
 * Returns: (transfer none): The matrix, column-major, the identity when
 * none is set; for the turning screen to draw through too.
 */
const float *
wild_colour_matrix (void)
{
  ensure_init ();
  return col.matrix;
}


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
    g_warning ("Colour shader failed to compile: %s", log);
    glDeleteShader (shader);
    return 0;
  }
  return shader;
}


static GLuint
link_program (const char *fragment_src)
{
  GLuint vs = compile (GL_VERTEX_SHADER, vertex_src);
  GLuint fs = compile (GL_FRAGMENT_SHADER, fragment_src);
  GLuint program;
  GLint ok = GL_FALSE;

  if (!vs || !fs) {
    glDeleteShader (vs);
    glDeleteShader (fs);
    return 0;
  }
  program = glCreateProgram ();
  glAttachShader (program, vs);
  glAttachShader (program, fs);
  glBindAttribLocation (program, 0, "pos");
  glLinkProgram (program);
  glDetachShader (program, vs);
  glDetachShader (program, fs);
  glDeleteShader (vs);
  glDeleteShader (fs);
  glGetProgramiv (program, GL_LINK_STATUS, &ok);
  if (!ok) {
    g_warning ("Colour shader failed to link");
    glDeleteProgram (program);
    return 0;
  }
  return program;
}


/**
 * wild_colour_render:
 * @output: The output to draw
 * @target: The buffer the output shows next
 *
 * Draws the scene through the colour matrix into @target.
 *
 * Returns: Whether @target was drawn. %FALSE means draw the frame as usual.
 */
gboolean
wild_colour_render (PhocOutput *output, struct wlr_buffer *target)
{
  static const GLfloat quad[] = { -0.5f, -0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f };
  PhocRenderer *renderer = phoc_server_get_renderer (phoc_server_get_default ());
  struct wlr_renderer *wlr_renderer = phoc_renderer_get_wlr_renderer (renderer);
  struct wlr_gles2_texture_attribs attribs;
  struct wlr_egl *egl;
  GLuint fbo, program;
  int width = output->wlr_output->width, height = output->wlr_output->height;

  if (!(col.active || wild_zoom_active ()) || !wlr_renderer_is_gles2 (wlr_renderer))
    return FALSE;

  egl = wlr_gles2_renderer_get_egl (wlr_renderer);
  if (!col.gl_tried) {
    col.gl_tried = TRUE;
    if (eglMakeCurrent (wlr_egl_get_display (egl), EGL_NO_SURFACE, EGL_NO_SURFACE, wlr_egl_get_context (egl))) {
      col.program = link_program (fragment_2d_src);
      if (wlr_gles2_renderer_check_ext (wlr_renderer, "GL_OES_EGL_image_external"))
        col.program_ext = link_program (fragment_ext_src);
      col.gl_ready = col.program != 0;
    }
  }
  if (!col.gl_ready)
    return FALSE;

  /* One off-screen frame per output size; another output, or the output
   * turning, makes it again. */
  if (col.output != output || col.width != width || col.height != height) {
    release_buffer ();
    col.buffer = wild_output_buffer_new (output);
    if (!col.buffer)
      return FALSE;
    col.texture = wlr_texture_from_buffer (wlr_renderer, col.buffer);
    if (!col.texture) {
      release_buffer ();
      return FALSE;
    }
    col.width = width;
    col.height = height;
    g_set_weak_pointer (&col.output, output);
  }
  if (!wild_render_scene (output, col.buffer))
    return FALSE;

  wlr_gles2_texture_get_attribs (col.texture, &attribs);
  program = attribs.target == GL_TEXTURE_EXTERNAL_OES ? col.program_ext : col.program;
  fbo = wlr_gles2_renderer_get_buffer_fbo (wlr_renderer, target);
  if (!program || !fbo ||
      !eglMakeCurrent (wlr_egl_get_display (egl), EGL_NO_SURFACE, EGL_NO_SURFACE, wlr_egl_get_context (egl)))
    return FALSE;

  glBindFramebuffer (GL_FRAMEBUFFER, fbo);
  glViewport (0, 0, width, height);
  glDisable (GL_SCISSOR_TEST);
  glDisable (GL_BLEND);
  glUseProgram (program);
  glActiveTexture (GL_TEXTURE0);
  glBindTexture (attribs.target, attribs.tex);
  {
    /* Magnified, pixels are smoothed; otherwise each lands on its own. */
    GLint filter = wild_zoom_active () ? GL_LINEAR : GL_NEAREST;
    float view[4];

    glTexParameteri (attribs.target, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri (attribs.target, GL_TEXTURE_MAG_FILTER, filter);
    wild_zoom_view (output, view);
    glUniform4fv (glGetUniformLocation (program, "view"), 1, view);
  }
  glUniform1i (glGetUniformLocation (program, "tex"), 0);
  glUniformMatrix4fv (glGetUniformLocation (program, "colour"), 1, GL_FALSE, col.matrix);
  glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, quad);
  glEnableVertexAttribArray (0);
  glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
  glDisableVertexAttribArray (0);
  glBindTexture (attribs.target, 0);
  glBindFramebuffer (GL_FRAMEBUFFER, 0);
  glUseProgram (0);
  glFlush ();
  eglMakeCurrent (wlr_egl_get_display (egl), EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  return TRUE;
}
