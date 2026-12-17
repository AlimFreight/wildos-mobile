/*
 * wild-screenrec: records the screen to an MP4 without slowing the phone.
 *
 *   wild-screenrec OUTPUT.mp4        stops and finishes the file on SIGINT
 *
 * wf-recorder, with a software encoder, takes every frame through shared
 * memory: the compositor reads the whole 1080x2400 frame back from the GPU
 * on its own thread, 147 ms a frame on the Pixel 6, against 1.5 ms to draw
 * one (tests/phone/record-smooth.sh). Here the compositor only copies the
 * frame into a GPU buffer of ours; this process turns it into YUV on the
 * GPU, reads that back and encodes H.264 with x264, at the screen's full
 * resolution. Frames come only when something on screen changed, so a still
 * screen costs nothing; timestamps follow the screen, at most 30 a second.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <drm_fourcc.h>
#include <gbm.h>
#include <wayland-client.h>

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>

#include "linux-dmabuf-v1-client-protocol.h"
#include "wlr-screencopy-unstable-v1-client-protocol.h"

#define MIN_FRAME_MS 33

static volatile sig_atomic_t stopping;

static struct {
    struct wl_display *display;
    struct wl_output *output;
    struct zwlr_screencopy_manager_v1 *screencopy;
    struct zwp_linux_dmabuf_v1 *dmabuf;

    struct gbm_device *gbm;
    EGLDisplay egl;
    EGLContext ctx;
    PFNEGLCREATEIMAGEKHRPROC create_image;
    PFNEGLDESTROYIMAGEKHRPROC destroy_image;
    PFNGLEGLIMAGETARGETTEXTURE2DOESPROC image_target;
    GLuint program, src_tex, dst_tex, fbo;
    GLint u_flip, u_size;

    /* The buffer the compositor copies into, remade when the size or
     * format changes (a turned screen). */
    struct gbm_bo *bo;
    struct wl_buffer *buffer;
    EGLImageKHR image;
    uint32_t format, width, height;

    /* This frame's request. */
    struct zwlr_screencopy_frame_v1 *frame;
    uint32_t frame_format, frame_width, frame_height;
    bool frame_dmabuf, frame_flip, frame_failed, frame_ready, first;

    /* The encoder, sized by the first frame. */
    int out_w, out_h;
    uint8_t *planes;
    AVFormatContext *mux;
    AVCodecContext *enc;
    AVStream *stream;
    AVFrame *yuv;
    int64_t start_ms, last_pts, last_capture_ms;
    long frames;
    int64_t gpu_us, convert_us, encode_us;
} s;

static int64_t now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void die(const char *what)
{
    fprintf(stderr, "wild-screenrec: %s\n", what);
    exit(1);
}

/* Wayland globals */

static void global_add(void *data, struct wl_registry *reg, uint32_t name, const char *iface, uint32_t version)
{
    if (!strcmp(iface, wl_output_interface.name) && !s.output) {
        s.output = wl_registry_bind(reg, name, &wl_output_interface, 1);
    } else if (!strcmp(iface, zwlr_screencopy_manager_v1_interface.name)) {
        s.screencopy = wl_registry_bind(reg, name, &zwlr_screencopy_manager_v1_interface, version < 3 ? version : 3);
    } else if (!strcmp(iface, zwp_linux_dmabuf_v1_interface.name) && version >= 2) {
        s.dmabuf = wl_registry_bind(reg, name, &zwp_linux_dmabuf_v1_interface, version < 3 ? version : 3);
    }
}

static void global_remove(void *data, struct wl_registry *reg, uint32_t name) {}

static const struct wl_registry_listener registry_listener = {global_add, global_remove};

/* The GPU side: EGL without a surface, one pass that scales the copied
 * frame into a half size texture. */

static GLuint compile(GLenum type, const char *src)
{
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, NULL);
    glCompileShader(sh);
    GLint ok;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(sh, sizeof log, NULL, log);
        fprintf(stderr, "wild-screenrec: shader: %s\n", log);
        exit(1);
    }
    return sh;
}

static void gpu_init(void)
{
    const char *node = getenv("WILD_SCREENREC_DRM");
    int fd = open(node ? node : "/dev/dri/renderD128", O_RDWR | O_CLOEXEC);
    if (fd < 0)
        die("cannot open the GPU's render node");
    s.gbm = gbm_create_device(fd);
    if (!s.gbm)
        die("no GBM device");

    PFNEGLGETPLATFORMDISPLAYEXTPROC get_display = (void *)eglGetProcAddress("eglGetPlatformDisplayEXT");
    s.egl = get_display(EGL_PLATFORM_GBM_KHR, s.gbm, NULL);
    if (!s.egl || !eglInitialize(s.egl, NULL, NULL))
        die("no EGL display");
    eglBindAPI(EGL_OPENGL_ES_API);
    static const EGLint ctx_attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    s.ctx = eglCreateContext(s.egl, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, ctx_attrs);
    if (s.ctx == EGL_NO_CONTEXT || !eglMakeCurrent(s.egl, EGL_NO_SURFACE, EGL_NO_SURFACE, s.ctx))
        die("no GLES context");
    s.create_image = (void *)eglGetProcAddress("eglCreateImageKHR");
    s.destroy_image = (void *)eglGetProcAddress("eglDestroyImageKHR");
    s.image_target = (void *)eglGetProcAddress("glEGLImageTargetTexture2DOES");
    if (!s.create_image || !s.destroy_image || !s.image_target)
        die("no EGL image import");

    /* One pass makes the frame's YUV 4:2:0 (BT.709, limited range, as
     * phones record), packed four samples to an RGBA pixel: rows 0 to H-1
     * are Y, then H/2 rows with U in the left half and V in the right. Read
     * back, that is the encoder's three planes as they stand, 1.5 bytes a
     * pixel instead of 4, and no conversion left for the CPU. Chroma takes
     * the middle of each 2x2 block, which linear filtering averages. The
     * sampler is external: it reads whatever layout the compositor's copy
     * has (tiled, compressed) as plain RGB. */
    GLuint vs = compile(GL_VERTEX_SHADER,
                        "attribute vec2 pos;\n"
                        "void main() { gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0); }\n");
    GLuint fs = compile(GL_FRAGMENT_SHADER,
                        "#extension GL_OES_EGL_image_external : require\n"
                        "precision highp float;\n"
                        "uniform samplerExternalOES tex;\n"
                        "uniform vec2 size;\n"
                        "uniform float flip;\n"
                        "vec3 rgb(vec2 px) {\n"
                        "  vec2 uv = px / size;\n"
                        "  uv.y = mix(uv.y, 1.0 - uv.y, flip);\n"
                        "  return texture2D(tex, uv).rgb;\n"
                        "}\n"
                        "const vec3 k709 = vec3(0.2126, 0.7152, 0.0722);\n"
                        "float luma(vec2 px) { return 16.0 / 255.0 + 219.0 / 255.0 * dot(rgb(px), k709); }\n"
                        "float chroma(vec2 px, bool v) {\n"
                        "  vec3 c = rgb(px);\n"
                        "  float y = dot(c, k709);\n"
                        "  float d = v ? (c.r - y) / 1.5748 : (c.b - y) / 1.8556;\n"
                        "  return 128.0 / 255.0 + 224.0 / 255.0 * d;\n"
                        "}\n"
                        "void main() {\n"
                        "  vec2 f = floor(gl_FragCoord.xy);\n"
                        "  if (f.y < size.y) {\n"
                        "    float x = f.x * 4.0 + 0.5;\n"
                        "    float y = f.y + 0.5;\n"
                        "    gl_FragColor = vec4(luma(vec2(x, y)), luma(vec2(x + 1.0, y)),\n"
                        "                        luma(vec2(x + 2.0, y)), luma(vec2(x + 3.0, y)));\n"
                        "  } else {\n"
                        "    float q = size.x / 8.0;\n"
                        "    bool v = f.x >= q;\n"
                        "    float x = (v ? f.x - q : f.x) * 8.0 + 1.0;\n"
                        "    float y = (f.y - size.y) * 2.0 + 1.0;\n"
                        "    gl_FragColor = vec4(chroma(vec2(x, y), v), chroma(vec2(x + 2.0, y), v),\n"
                        "                        chroma(vec2(x + 4.0, y), v), chroma(vec2(x + 6.0, y), v));\n"
                        "  }\n"
                        "}\n");
    s.program = glCreateProgram();
    glAttachShader(s.program, vs);
    glAttachShader(s.program, fs);
    glBindAttribLocation(s.program, 0, "pos");
    glLinkProgram(s.program);
    GLint linked;
    glGetProgramiv(s.program, GL_LINK_STATUS, &linked);
    if (!linked)
        die("cannot link the conversion shader");
    s.u_flip = glGetUniformLocation(s.program, "flip");
    s.u_size = glGetUniformLocation(s.program, "size");
    glGenTextures(1, &s.src_tex);
}

static void drop_buffer(void)
{
    if (s.buffer)
        wl_buffer_destroy(s.buffer);
    if (s.image)
        s.destroy_image(s.egl, s.image);
    if (s.bo)
        gbm_bo_destroy(s.bo);
    s.buffer = NULL;
    s.image = NULL;
    s.bo = NULL;
}

static bool make_buffer(uint32_t format, uint32_t w, uint32_t h)
{
    drop_buffer();
    s.bo = gbm_bo_create(s.gbm, w, h, format, GBM_BO_USE_RENDERING);
    if (!s.bo)
        return false;
    int fd = gbm_bo_get_fd(s.bo);
    uint32_t stride = gbm_bo_get_stride(s.bo);
    uint32_t offset = gbm_bo_get_offset(s.bo, 0);
    uint64_t mod = gbm_bo_get_modifier(s.bo);

    struct zwp_linux_buffer_params_v1 *params = zwp_linux_dmabuf_v1_create_params(s.dmabuf);
    zwp_linux_buffer_params_v1_add(params, fd, 0, offset, stride, mod >> 32, mod & 0xffffffff);
    s.buffer = zwp_linux_buffer_params_v1_create_immed(params, w, h, format, 0);
    zwp_linux_buffer_params_v1_destroy(params);

    EGLint attrs[] = {
        EGL_WIDTH, (EGLint)w, EGL_HEIGHT, (EGLint)h, EGL_LINUX_DRM_FOURCC_EXT, (EGLint)format,
        EGL_DMA_BUF_PLANE0_FD_EXT, fd, EGL_DMA_BUF_PLANE0_OFFSET_EXT, (EGLint)offset,
        EGL_DMA_BUF_PLANE0_PITCH_EXT, (EGLint)stride,
        EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, (EGLint)(mod & 0xffffffff),
        EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, (EGLint)(mod >> 32),
        EGL_NONE,
    };
    if (mod == DRM_FORMAT_MOD_INVALID)
        attrs[12] = EGL_NONE;
    s.image = s.create_image(s.egl, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, attrs);
    close(fd);
    if (s.image == EGL_NO_IMAGE_KHR) {
        s.image = NULL;
        return false;
    }
    s.format = format;
    s.width = w;
    s.height = h;
    return true;
}

/* The encoder */

static void encoder_open(const char *path, int w, int h)
{
    /* The screen's own resolution, as Android records it: 1080x2400 on the
     * Pixel 6. A multiple of 8 across, for the packed planes. */
    s.out_w = w & ~7;
    s.out_h = h & ~1;
    s.planes = malloc((size_t)s.out_w * s.out_h * 3 / 2);

    glGenTextures(1, &s.dst_tex);
    glBindTexture(GL_TEXTURE_2D, s.dst_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, s.out_w / 4, s.out_h * 3 / 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glGenFramebuffers(1, &s.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, s.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s.dst_tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        die("cannot draw the converted frame");

    const AVCodec *codec = avcodec_find_encoder_by_name("libx264");
    if (!codec)
        die("no x264 encoder");
    if (avformat_alloc_output_context2(&s.mux, NULL, "mp4", path) < 0)
        die("cannot make the MP4");
    s.stream = avformat_new_stream(s.mux, NULL);
    s.enc = avcodec_alloc_context3(codec);
    s.enc->width = s.out_w;
    s.enc->height = s.out_h;
    s.enc->pix_fmt = AV_PIX_FMT_YUV420P;
    s.enc->time_base = (AVRational){1, 1000};
    s.enc->framerate = (AVRational){30, 1};
    s.enc->gop_size = 60;
    s.enc->colorspace = AVCOL_SPC_BT709;
    s.enc->color_primaries = AVCOL_PRI_BT709;
    s.enc->color_trc = AVCOL_TRC_BT709;
    s.enc->color_range = AVCOL_RANGE_MPEG;
    /* Frame threads, not zerolatency's slices: a recording can wait for
     * its frames, and the encoder then keeps up across four cores. */
    s.enc->thread_count = 4;
    if (s.mux->oformat->flags & AVFMT_GLOBALHEADER)
        s.enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    av_opt_set(s.enc->priv_data, "preset", "ultrafast", 0);
    av_opt_set(s.enc->priv_data, "crf", "23", 0);
    if (avcodec_open2(s.enc, codec, NULL) < 0)
        die("cannot start x264");
    avcodec_parameters_from_context(s.stream->codecpar, s.enc);
    s.stream->time_base = s.enc->time_base;
    if (avio_open(&s.mux->pb, path, AVIO_FLAG_WRITE) < 0)
        die("cannot write the file");
    if (avformat_write_header(s.mux, NULL) < 0)
        die("cannot write the MP4 header");

    s.yuv = av_frame_alloc();
}

static void write_packets(void)
{
    AVPacket *pkt = av_packet_alloc();
    while (avcodec_receive_packet(s.enc, pkt) == 0) {
        av_packet_rescale_ts(pkt, s.enc->time_base, s.stream->time_base);
        pkt->stream_index = s.stream->index;
        av_interleaved_write_frame(s.mux, pkt);
    }
    av_packet_free(&pkt);
}

static void encode_frame(void)
{
    glBindFramebuffer(GL_FRAMEBUFFER, s.fbo);
    glViewport(0, 0, s.out_w / 4, s.out_h * 3 / 2);
    glUseProgram(s.program);
    /* Target row r is read back r-th and samples the image's row r from
     * the top, so the top of the screen starts each plane. */
    glUniform1f(s.u_flip, s.frame_flip ? 1.0f : 0.0f);
    glUniform2f(s.u_size, s.out_w, s.out_h);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_EXTERNAL_OES, s.src_tex);
    s.image_target(GL_TEXTURE_EXTERNAL_OES, s.image);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    static const GLfloat quad[] = {0, 0, 1, 0, 0, 1, 1, 1};
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, quad);
    glEnableVertexAttribArray(0);
    int64_t t0 = now_us();
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glReadPixels(0, 0, s.out_w / 4, s.out_h * 3 / 2, GL_RGBA, GL_UNSIGNED_BYTE, s.planes);
    int64_t t1 = now_us();

    /* The planes in place: each packed row is W bytes, so Y rows are W
     * apart, and U and V share rows, W apart, V from the middle. The
     * encoder copies a frame that is not its own before using it. */
    av_frame_unref(s.yuv);
    s.yuv->format = AV_PIX_FMT_YUV420P;
    s.yuv->width = s.out_w;
    s.yuv->height = s.out_h;
    s.yuv->color_range = AVCOL_RANGE_MPEG;
    s.yuv->colorspace = AVCOL_SPC_BT709;
    s.yuv->data[0] = s.planes;
    s.yuv->data[1] = s.planes + (size_t)s.out_w * s.out_h;
    s.yuv->data[2] = s.yuv->data[1] + s.out_w / 2;
    s.yuv->linesize[0] = s.yuv->linesize[1] = s.yuv->linesize[2] = s.out_w;
    int64_t t2 = now_us();

    int64_t pts = now_ms() - s.start_ms;
    if (pts <= s.last_pts)
        pts = s.last_pts + 1;
    s.last_pts = pts;
    s.yuv->pts = pts;
    if (avcodec_send_frame(s.enc, s.yuv) == 0)
        write_packets();
    s.frames++;
    s.gpu_us += t1 - t0;
    s.convert_us += t2 - t1;
    s.encode_us += now_us() - t2;
}

static void encoder_close(void)
{
    if (!s.enc)
        return;
    avcodec_send_frame(s.enc, NULL);
    write_packets();
    av_write_trailer(s.mux);
    avio_closep(&s.mux->pb);
}

/* One screencopy frame */

static void frame_buffer(void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t format, uint32_t w, uint32_t h,
                         uint32_t stride)
{
}

static void frame_dmabuf(void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t format, uint32_t w, uint32_t h)
{
    s.frame_dmabuf = true;
    s.frame_format = format;
    s.frame_width = w;
    s.frame_height = h;
}

static void frame_buffer_done(void *data, struct zwlr_screencopy_frame_v1 *f)
{
    if (!s.frame_dmabuf) {
        fprintf(stderr, "wild-screenrec: the compositor offers no GPU buffer to copy into\n");
        exit(1);
    }
    if (!s.bo || s.frame_format != s.format || s.frame_width != s.width || s.frame_height != s.height) {
        if (!make_buffer(s.frame_format, s.frame_width, s.frame_height))
            die("cannot make a GPU buffer for the frame");
    }
    if (s.first)
        zwlr_screencopy_frame_v1_copy(f, s.buffer);
    else
        zwlr_screencopy_frame_v1_copy_with_damage(f, s.buffer);
}

static void frame_flags(void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t flags)
{
    s.frame_flip = flags & ZWLR_SCREENCOPY_FRAME_V1_FLAGS_Y_INVERT;
}

static void frame_ready(void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t sec_hi, uint32_t sec_lo,
                        uint32_t nsec)
{
    s.frame_ready = true;
}

static void frame_failed(void *data, struct zwlr_screencopy_frame_v1 *f)
{
    s.frame_failed = true;
}

static void frame_damage(void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t x, uint32_t y, uint32_t w,
                         uint32_t h)
{
}

static const struct zwlr_screencopy_frame_v1_listener frame_listener = {
    .buffer = frame_buffer,
    .flags = frame_flags,
    .ready = frame_ready,
    .failed = frame_failed,
    .damage = frame_damage,
    .linux_dmabuf = frame_dmabuf,
    .buffer_done = frame_buffer_done,
};

static void capture(void)
{
    s.frame_dmabuf = s.frame_failed = s.frame_ready = false;
    s.frame = zwlr_screencopy_manager_v1_capture_output(s.screencopy, 0, s.output);
    zwlr_screencopy_frame_v1_add_listener(s.frame, &frame_listener, NULL);
    s.last_capture_ms = now_ms();
}

static void on_signal(int sig)
{
    stopping = 1;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: wild-screenrec OUTPUT.mp4\n");
        return 2;
    }
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    s.display = wl_display_connect(NULL);
    if (!s.display)
        die("no Wayland display");
    struct wl_registry *reg = wl_display_get_registry(s.display);
    wl_registry_add_listener(reg, &registry_listener, NULL);
    wl_display_roundtrip(s.display);
    if (!s.output || !s.screencopy || !s.dmabuf)
        die("the compositor lacks screencopy or dmabuf");
    if (zwlr_screencopy_manager_v1_get_version(s.screencopy) < 3)
        die("the compositor's screencopy cannot copy into GPU buffers");

    gpu_init();
    s.start_ms = now_ms();
    s.last_pts = -1;
    s.first = true;
    capture();

    int failures = 0;
    struct pollfd pfd = {.fd = wl_display_get_fd(s.display), .events = POLLIN};
    while (!stopping) {
        while (wl_display_prepare_read(s.display) != 0)
            wl_display_dispatch_pending(s.display);
        wl_display_flush(s.display);
        int r = poll(&pfd, 1, 200);
        if (r > 0)
            wl_display_read_events(s.display);
        else
            wl_display_cancel_read(s.display);
        if (wl_display_dispatch_pending(s.display) < 0)
            die("lost the compositor");
        if (!s.frame || !(s.frame_ready || s.frame_failed))
            continue;

        if (s.frame_ready) {
            failures = 0;
            if (!s.enc)
                encoder_open(argv[1], s.frame_width, s.frame_height);
            encode_frame();
            s.first = false;
        } else if (++failures == 50) {
            /* The screen is off: copies fail until it is back. */
            fprintf(stderr, "wild-screenrec: copies failing, still trying\n");
        }
        zwlr_screencopy_frame_v1_destroy(s.frame);
        s.frame = NULL;

        /* At most 30 frames a second; a failed copy waits a little. */
        int64_t wait = (s.frame_failed ? 100 : MIN_FRAME_MS) - (now_ms() - s.last_capture_ms);
        while (wait > 0 && !stopping) {
            struct timespec ts = {0, (wait > 20 ? 20 : wait) * 1000000L};
            nanosleep(&ts, NULL);
            wait -= 20;
        }
        if (!stopping)
            capture();
    }
    encoder_close();
    if (s.frames)
        fprintf(stderr, "wild-screenrec: %ld frames, %dx%d, a frame took %.1f ms to draw and read back, "
                        "%.1f to convert, %.1f to encode\n",
                s.frames, s.out_w, s.out_h, s.gpu_us / 1000.0 / s.frames, s.convert_us / 1000.0 / s.frames,
                s.encode_us / 1000.0 / s.frames);
    else
        fprintf(stderr, "wild-screenrec: no frames\n");
    if (!s.frames) {
        unlink(argv[1]);
        return 1;
    }
    return 0;
}
