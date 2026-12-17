#include "glframes.h"

#include "drape/gl_functions.hpp"

#include "base/assert.hpp"

#include <QOpenGLExtraFunctions>
#include <QThread>

namespace
{
QOpenGLExtraFunctions *gl()
{
    return QOpenGLContext::currentContext()->extraFunctions();
}
} // namespace

Framebuffer::Framebuffer(QSize size) : m_size(size)
{
    auto *f = gl();
    f->glGenTextures(1, &m_texture);
    f->glBindTexture(GL_TEXTURE_2D, m_texture);
    f->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.width(), size.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    f->glBindTexture(GL_TEXTURE_2D, 0);

    f->glGenRenderbuffers(1, &m_depth);
    f->glBindRenderbuffer(GL_RENDERBUFFER, m_depth);
    // Drape draws 3D buildings and the route with depth, and some layers
    // with the stencil.
    f->glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, size.width(), size.height());
    f->glBindRenderbuffer(GL_RENDERBUFFER, 0);

    f->glGenFramebuffers(1, &m_fbo);
    f->glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    f->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0);
    f->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_depth);
    CHECK_EQUAL(f->glCheckFramebufferStatus(GL_FRAMEBUFFER), GL_FRAMEBUFFER_COMPLETE, ());
    f->glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

Framebuffer::~Framebuffer()
{
    if (!QOpenGLContext::currentContext()) {
        return; // the context went first; it took its objects with it
    }
    auto *f = gl();
    f->glDeleteFramebuffers(1, &m_fbo);
    f->glDeleteRenderbuffers(1, &m_depth);
    f->glDeleteTextures(1, &m_texture);
}

void Framebuffer::bind()
{
    gl()->glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
}

DrawContext::DrawContext(QOpenGLContext *root, QOffscreenSurface *surface, std::function<void()> frameReady,
                         const std::atomic<bool> *shuttingDown)
    : m_surface(surface), m_ctx(std::make_unique<QOpenGLContext>()), m_frameReady(std::move(frameReady)),
      m_shuttingDown(shuttingDown)
{
    m_ctx->setFormat(root->format());
    m_ctx->setShareContext(root);
    CHECK(m_ctx->create(), ());
}

DrawContext::~DrawContext()
{
    // The context was made on drape's render thread and Qt only lets that
    // thread make it current: from the GUI thread, where the map item is
    // destroyed, makeCurrent aborted Maps on every close. DoneCurrent frees
    // the framebuffers on drape's thread as it shuts down; whatever is left
    // is let go without GL calls and goes with the process.
    if (m_ctx->thread() == QThread::currentThread() && m_ctx->makeCurrent(m_surface)) {
        m_front.reset();
        m_back.reset();
        m_acquired.reset();
        m_ctx->doneCurrent();
        return;
    }
    for (auto *fb : {m_front.get(), m_back.get(), m_acquired.get()}) {
        if (fb) {
            fb->forget();
        }
    }
}

void DrawContext::Present()
{
    GLFunctions::glFinish();
    {
        std::lock_guard lock(m_mutex);
        std::swap(m_front, m_back);
        m_frameUpdated = true;
    }
    // Drape only presents when something changed, so the map costs nothing
    // while it is still: the item repaints only when told here.
    if (m_frameReady) {
        m_frameReady();
    }
}

void DrawContext::MakeCurrent()
{
    CHECK(m_ctx->makeCurrent(m_surface), ());
    m_available = true;
}

void DrawContext::DoneCurrent()
{
    m_available = false;
    if (m_shuttingDown && *m_shuttingDown) {
        std::lock_guard lock(m_mutex);
        m_front.reset();
        m_back.reset();
        m_acquired.reset();
    }
    m_ctx->doneCurrent();
}

void DrawContext::SetFramebuffer(ref_ptr<dp::BaseFramebuffer> framebuffer)
{
    if (framebuffer) {
        framebuffer->Bind();
    } else if (m_back) {
        m_back->bind();
    }
}

void DrawContext::Resize(uint32_t w, uint32_t h)
{
    CHECK(m_available, ());
    std::lock_guard lock(m_mutex);
    if (int(w) == m_width && int(h) == m_height && m_back) {
        return;
    }
    m_width = int(w);
    m_height = int(h);
    m_frameRect = QRectF(0, 0, w, h);
    const QSize size(m_width, m_height);
    m_back = std::make_unique<Framebuffer>(size);
    m_front = std::make_unique<Framebuffer>(size);
    m_acquired = std::make_unique<Framebuffer>(size);
    m_frameUpdated = false;
}

bool DrawContext::acquireFrame()
{
    if (!m_available) {
        return false;
    }
    std::lock_guard lock(m_mutex);
    if (m_frameUpdated) {
        m_acquiredRect = m_frameRect;
        std::swap(m_acquired, m_front);
        m_frameUpdated = false;
    }
    return m_acquired != nullptr && !m_acquiredRect.isEmpty();
}

unsigned DrawContext::textureHandle() const
{
    return m_acquired ? m_acquired->texture() : 0;
}

QSize DrawContext::textureSize() const
{
    return m_acquired ? m_acquired->size() : QSize();
}

UploadContext::UploadContext(QOpenGLContext *root, QOffscreenSurface *surface)
    : m_surface(surface), m_ctx(std::make_unique<QOpenGLContext>())
{
    m_ctx->setFormat(root->format());
    m_ctx->setShareContext(root);
    CHECK(m_ctx->create(), ());
}

UploadContext::~UploadContext() = default;

void UploadContext::MakeCurrent()
{
    m_ctx->makeCurrent(m_surface);
}

void UploadContext::DoneCurrent()
{
    m_ctx->doneCurrent();
}

namespace
{
std::unique_ptr<QOffscreenSurface> makeSurface(QOpenGLContext *root)
{
    auto s = std::make_unique<QOffscreenSurface>(root->screen());
    s->setFormat(root->format());
    s->create();
    return s;
}
} // namespace

ContextFactory::ContextFactory(QOpenGLContext *root, std::function<void()> frameReady)
    : m_root(root), m_frameReady(std::move(frameReady)), m_drawSurface(makeSurface(root)),
      m_uploadSurface(makeSurface(root))
{
}

ContextFactory::~ContextFactory()
{
    m_draw.reset();
    m_upload.reset();
    m_drawSurface->destroy();
    m_uploadSurface->destroy();
}

dp::GraphicsContext *ContextFactory::GetDrawContext()
{
    if (!m_draw) {
        m_draw = std::make_unique<DrawContext>(m_root, m_drawSurface.get(), m_frameReady, &m_shuttingDown);
    }
    return m_draw.get();
}

dp::GraphicsContext *ContextFactory::GetResourcesUploadContext()
{
    if (!m_upload) {
        m_upload = std::make_unique<UploadContext>(m_root, m_uploadSurface.get());
    }
    return m_upload.get();
}
