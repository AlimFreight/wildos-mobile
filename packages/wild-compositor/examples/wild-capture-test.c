/*
 * Copyright (C) 2026 Wild OS
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Times a full-screen capture over wlr-screencopy, the way the shell takes
 * a screenshot: from capture_output to ready, with the screen still and
 * while it is changing. Optionally writes the last capture as a PPM.
 *
 *   wild-capture-test [COUNT] [FILE.ppm]
 */

#define _GNU_SOURCE

#include "wlr-screencopy-unstable-v1-client-protocol.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>

static struct wl_shm *shm;
static struct wl_output *output;
static struct zwlr_screencopy_manager_v1 *manager;

static struct {
  struct wl_buffer *buffer;
  void *data;
  uint32_t format, width, height, stride;
  bool done, failed, y_invert;
  double started_ms;
} frame;


static double
now_ms (void)
{
  struct timespec ts;

  clock_gettime (CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}


static void
frame_buffer (void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t format,
              uint32_t width, uint32_t height, uint32_t stride)
{
  frame.format = format;
  frame.width = width;
  frame.height = height;
  frame.stride = stride;
}

static void
frame_flags (void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t flags)
{
  frame.y_invert = flags & ZWLR_SCREENCOPY_FRAME_V1_FLAGS_Y_INVERT;
}

static void
frame_ready (void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t sec_hi, uint32_t sec_lo,
             uint32_t nsec)
{
  frame.done = true;
}

static void
frame_failed (void *data, struct zwlr_screencopy_frame_v1 *f)
{
  frame.failed = true;
  frame.done = true;
}

static void frame_damage (void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t x, uint32_t y,
                          uint32_t w, uint32_t h) {}

static void
frame_buffer_done (void *data, struct zwlr_screencopy_frame_v1 *f)
{
  size_t size = (size_t)frame.stride * frame.height;

  if (!frame.buffer) {
    int fd = memfd_create ("wild-capture-test", MFD_CLOEXEC);

    if (fd < 0 || ftruncate (fd, size) < 0)
      exit (1);
    frame.data = mmap (NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    struct wl_shm_pool *pool = wl_shm_create_pool (shm, fd, size);
    frame.buffer = wl_shm_pool_create_buffer (pool, 0, frame.width, frame.height, frame.stride,
                                              frame.format);
    wl_shm_pool_destroy (pool);
    close (fd);
  }
  zwlr_screencopy_frame_v1_copy (f, frame.buffer);
}

static void frame_linux_dmabuf (void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t fmt,
                                uint32_t w, uint32_t h) {}

static const struct zwlr_screencopy_frame_v1_listener frame_listener = {
  .buffer = frame_buffer,
  .flags = frame_flags,
  .ready = frame_ready,
  .failed = frame_failed,
  .damage = frame_damage,
  .linux_dmabuf = frame_linux_dmabuf,
  .buffer_done = frame_buffer_done,
};


static void
global (void *data, struct wl_registry *registry, uint32_t name, const char *interface,
        uint32_t version)
{
  if (strcmp (interface, wl_shm_interface.name) == 0)
    shm = wl_registry_bind (registry, name, &wl_shm_interface, 1);
  else if (strcmp (interface, wl_output_interface.name) == 0 && !output)
    output = wl_registry_bind (registry, name, &wl_output_interface, 1);
  else if (strcmp (interface, zwlr_screencopy_manager_v1_interface.name) == 0)
    manager = wl_registry_bind (registry, name, &zwlr_screencopy_manager_v1_interface, 3);
}

static void global_remove (void *d, struct wl_registry *r, uint32_t n) {}

static const struct wl_registry_listener registry_listener = {
  .global = global,
  .global_remove = global_remove,
};


static void
write_ppm (const char *path)
{
  FILE *f = fopen (path, "wb");

  if (!f)
    return;
  fprintf (f, "P6\n%u %u\n255\n", frame.width, frame.height);
  for (uint32_t y = 0; y < frame.height; y++) {
    uint32_t row = frame.y_invert ? frame.height - 1 - y : y;
    const uint32_t *px = (const uint32_t *)((const char *)frame.data + (size_t)row * frame.stride);

    for (uint32_t x = 0; x < frame.width; x++) {
      unsigned char rgb[3] = { px[x] >> 16, px[x] >> 8, px[x] };
      fwrite (rgb, 1, 3, f);
    }
  }
  fclose (f);
}


int
main (int argc, char **argv)
{
  int count = argc > 1 ? atoi (argv[1]) : 10;
  struct wl_display *display = wl_display_connect (NULL);
  double total = 0, worst = 0;

  if (!display)
    return 1;

  struct wl_registry *registry = wl_display_get_registry (display);
  wl_registry_add_listener (registry, &registry_listener, NULL);
  wl_display_roundtrip (display);
  if (!shm || !output || !manager) {
    fprintf (stderr, "wild-capture-test: no screencopy\n");
    return 1;
  }

  for (int i = 0; i < count; i++) {
    struct zwlr_screencopy_frame_v1 *f;
    double ms;

    frame.done = frame.failed = false;
    frame.started_ms = now_ms ();
    f = zwlr_screencopy_manager_v1_capture_output (manager, 0, output);
    zwlr_screencopy_frame_v1_add_listener (f, &frame_listener, NULL);
    while (!frame.done && wl_display_dispatch (display) != -1)
      ;
    ms = now_ms () - frame.started_ms;
    zwlr_screencopy_frame_v1_destroy (f);
    if (frame.failed) {
      fprintf (stderr, "wild-capture-test: capture %d failed\n", i);
      return 1;
    }
    total += ms;
    if (ms > worst)
      worst = ms;
    printf ("capture %d: %.2f ms\n", i, ms);
    usleep (200000);
  }

  printf ("captures=%d mean_ms=%.2f max_ms=%.2f size=%ux%u\n", count, total / count, worst,
          frame.width, frame.height);
  if (argc > 2)
    write_ppm (argv[2]);
  return 0;
}
