/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A fullscreen app window with nothing on it but one buffer, redrawn every
 * frame, for checking whether the compositor hands it straight to the
 * display (direct scanout) instead of compositing it. Run the compositor
 * with WILD_COMPOSITOR_FRAME_LOG set and look for "scanout ... on", or with
 * G_MESSAGES_DEBUG=phoc-output for the reason when it does not.
 *
 *   wild-scanout-test [--dmabuf DRM_DEVICE] [SECONDS]
 *
 * Display hardware can only show buffers it can address, and a shared
 * memory buffer is not one of them. --dmabuf allocates the window's buffers
 * with GBM on the given DRM device (linear, scanout capable) and passes them
 * over linux-dmabuf, the way a GPU-rendered app does.
 */

#define _GNU_SOURCE

#include "linux-dmabuf-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"

#include <drm_fourcc.h>
#include <fcntl.h>
#include <gbm.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct xdg_wm_base *wm_base;
static struct zwp_linux_dmabuf_v1 *dmabuf;
static struct wl_surface *surface;
static struct wl_buffer *buffers[2];
static uint32_t *pixels[2];
static uint32_t strides[2];
static struct gbm_device *gbm;
static struct gbm_bo *bos[2];
static const char *drm_device;
static bool busy[2];
static int width, height;
static bool configured;
static unsigned frame;


static void
buffer_release (void *data, struct wl_buffer *buffer)
{
  busy[(intptr_t)data] = false;
}

static const struct wl_buffer_listener buffer_listener = { .release = buffer_release };


static void
make_shm_buffers (void)
{
  int stride = width * 4;
  size_t size = (size_t)stride * height;
  int fd = memfd_create ("wild-scanout-test", MFD_CLOEXEC);

  if (fd < 0 || ftruncate (fd, size * 2) < 0)
    exit (1);

  char *data = mmap (NULL, size * 2, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  struct wl_shm_pool *pool = wl_shm_create_pool (shm, fd, size * 2);

  for (int i = 0; i < 2; i++) {
    buffers[i] = wl_shm_pool_create_buffer (pool, size * i, width, height, stride,
                                            WL_SHM_FORMAT_XRGB8888);
    pixels[i] = (uint32_t *)(data + size * i);
    strides[i] = stride;
    wl_buffer_add_listener (buffers[i], &buffer_listener, (void *)(intptr_t)i);
  }
  wl_shm_pool_destroy (pool);
  close (fd);
}


static void
make_dmabuf_buffers (void)
{
  int drm_fd = open (drm_device, O_RDWR | O_CLOEXEC);

  if (drm_fd < 0 || !(gbm = gbm_create_device (drm_fd))) {
    fprintf (stderr, "wild-scanout-test: no GBM on %s\n", drm_device);
    exit (1);
  }

  for (int i = 0; i < 2; i++) {
    struct zwp_linux_buffer_params_v1 *params;
    uint64_t modifier;
    int fd;

    bos[i] = gbm_bo_create (gbm, width, height, GBM_FORMAT_XRGB8888,
                            GBM_BO_USE_SCANOUT | GBM_BO_USE_LINEAR);
    if (!bos[i]) {
      fprintf (stderr, "wild-scanout-test: could not allocate a scanout buffer\n");
      exit (1);
    }

    fd = gbm_bo_get_fd (bos[i]);
    modifier = gbm_bo_get_modifier (bos[i]);
    if (modifier == DRM_FORMAT_MOD_INVALID)
      modifier = DRM_FORMAT_MOD_LINEAR;

    params = zwp_linux_dmabuf_v1_create_params (dmabuf);
    zwp_linux_buffer_params_v1_add (params, fd, 0, gbm_bo_get_offset (bos[i], 0),
                                    gbm_bo_get_stride (bos[i]), modifier >> 32,
                                    modifier & 0xffffffff);
    buffers[i] = zwp_linux_buffer_params_v1_create_immed (params, width, height,
                                                          DRM_FORMAT_XRGB8888, 0);
    zwp_linux_buffer_params_v1_destroy (params);
    close (fd);
    wl_buffer_add_listener (buffers[i], &buffer_listener, (void *)(intptr_t)i);
  }
}


static void draw (void);

static void
frame_done (void *data, struct wl_callback *cb, uint32_t time)
{
  wl_callback_destroy (cb);
  draw ();
}

static const struct wl_callback_listener frame_listener = { .done = frame_done };


/* A band that moves down the screen, so every frame has new content */
static void
fill (uint32_t *px, uint32_t stride)
{
  int band = (frame * 4) % height;

  for (int y = 0; y < height; y++) {
    uint32_t c = (y >= band && y < band + 40) ? 0xffff8a3d : 0xff17181b;
    uint32_t *row = (uint32_t *)((char *)px + (size_t)y * stride);

    for (int x = 0; x < width; x++)
      row[x] = c;
  }
}


static void
draw (void)
{
  int i = busy[0] ? 1 : 0;

  if (busy[i]) {
    wl_callback_add_listener (wl_surface_frame (surface), &frame_listener, NULL);
    wl_surface_commit (surface);
    return;
  }

  if (gbm) {
    uint32_t stride;
    void *map_data = NULL;
    void *px = gbm_bo_map (bos[i], 0, 0, width, height, GBM_BO_TRANSFER_WRITE, &stride, &map_data);

    if (px) {
      fill (px, stride);
      gbm_bo_unmap (bos[i], map_data);
    }
  } else {
    fill (pixels[i], strides[i]);
  }

  wl_surface_attach (surface, buffers[i], 0, 0);
  wl_surface_damage_buffer (surface, 0, 0, width, height);
  wl_callback_add_listener (wl_surface_frame (surface), &frame_listener, NULL);
  busy[i] = true;
  frame++;
  wl_surface_commit (surface);
}


static void
toplevel_configure (void *data, struct xdg_toplevel *toplevel, int32_t w, int32_t h,
                    struct wl_array *states)
{
  if (w > 0 && h > 0 && !configured) {
    width = w;
    height = h;
  }
}

static void toplevel_close (void *data, struct xdg_toplevel *t) { exit (0); }
static void toplevel_bounds (void *d, struct xdg_toplevel *t, int32_t w, int32_t h) {}
static void toplevel_caps (void *d, struct xdg_toplevel *t, struct wl_array *c) {}

static const struct xdg_toplevel_listener toplevel_listener = {
  .configure = toplevel_configure,
  .close = toplevel_close,
  .configure_bounds = toplevel_bounds,
  .wm_capabilities = toplevel_caps,
};


static void
surface_configure (void *data, struct xdg_surface *xdg_surface, uint32_t serial)
{
  xdg_surface_ack_configure (xdg_surface, serial);
  if (configured || width == 0)
    return;

  configured = true;
  if (drm_device)
    make_dmabuf_buffers ();
  else
    make_shm_buffers ();
  draw ();
}

static const struct xdg_surface_listener surface_listener = { .configure = surface_configure };


static void
wm_ping (void *data, struct xdg_wm_base *base, uint32_t serial)
{
  xdg_wm_base_pong (base, serial);
}

static const struct xdg_wm_base_listener wm_listener = { .ping = wm_ping };


static void
global (void *data, struct wl_registry *registry, uint32_t name, const char *interface,
        uint32_t version)
{
  if (strcmp (interface, wl_compositor_interface.name) == 0)
    compositor = wl_registry_bind (registry, name, &wl_compositor_interface, 4);
  else if (strcmp (interface, wl_shm_interface.name) == 0)
    shm = wl_registry_bind (registry, name, &wl_shm_interface, 1);
  else if (strcmp (interface, zwp_linux_dmabuf_v1_interface.name) == 0 && version >= 3)
    dmabuf = wl_registry_bind (registry, name, &zwp_linux_dmabuf_v1_interface, 3);
  else if (strcmp (interface, xdg_wm_base_interface.name) == 0) {
    wm_base = wl_registry_bind (registry, name, &xdg_wm_base_interface, 4);
    xdg_wm_base_add_listener (wm_base, &wm_listener, NULL);
  }
}

static void global_remove (void *d, struct wl_registry *r, uint32_t n) {}

static const struct wl_registry_listener registry_listener = {
  .global = global,
  .global_remove = global_remove,
};


int
main (int argc, char **argv)
{
  int seconds = 10;

  for (int i = 1; i < argc; i++) {
    if (strcmp (argv[i], "--dmabuf") == 0 && i + 1 < argc)
      drm_device = argv[++i];
    else
      seconds = atoi (argv[i]);
  }

  struct wl_display *display = wl_display_connect (NULL);
  if (!display)
    return 1;

  struct wl_registry *registry = wl_display_get_registry (display);
  wl_registry_add_listener (registry, &registry_listener, NULL);
  wl_display_roundtrip (display);
  if (!compositor || !shm || !wm_base)
    return 1;
  if (drm_device && !dmabuf) {
    fprintf (stderr, "wild-scanout-test: the compositor offers no linux-dmabuf\n");
    return 1;
  }

  surface = wl_compositor_create_surface (compositor);
  struct xdg_surface *xdg_surface = xdg_wm_base_get_xdg_surface (wm_base, surface);
  xdg_surface_add_listener (xdg_surface, &surface_listener, NULL);
  struct xdg_toplevel *toplevel = xdg_surface_get_toplevel (xdg_surface);
  xdg_toplevel_add_listener (toplevel, &toplevel_listener, NULL);
  xdg_toplevel_set_app_id (toplevel, "org.wildos.ScanoutTest");
  xdg_toplevel_set_fullscreen (toplevel, NULL);
  wl_surface_commit (surface);

  time_t end = time (NULL) + seconds;
  while (time (NULL) < end && wl_display_dispatch (display) != -1)
    ;

  fprintf (stderr, "wild-scanout-test: %u frames in %d s (%s)\n", frame, seconds,
           drm_device ? "dmabuf" : "shm");
  return 0;
}
