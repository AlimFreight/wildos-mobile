#pragma once

// The bridge between the CoMaps renderer (drape) and Qt Quick. Drape draws
// on threads of its own, each with its own OpenGL ES context shared with
// Qt Quick's, into one of three framebuffers: back (being drawn), front
// (finished) and acquired (on screen). The map item takes the newest
// finished frame as a texture. Written against QtGui's OpenGL functions
// only, because Qt's OpenGL module is not part of the platform.

#include "drape/graphics_context_factory.hpp"
#include "drape/oglcontext.hpp"

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QRectF>
#include <QSize>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

class Framebuffer
{
public:
    explicit Framebuffer(QSize size);
    ~Framebuffer();
    void bind();
    unsigned texture() const { return m_texture; }
    QSize size() const { return m_size; }
    // Lets the objects go without GL calls: on a thread where another
    // context is current, deleting these names would delete its objects.
    void forget() { m_fbo = m_texture = m_depth = 0; }

private:
    QSize m_size;
    unsigned m_fbo = 0;
    unsigned m_texture = 0;
    unsigned m_depth = 0;
};

class DrawContext : public dp::OGLContext
{
public:
    DrawContext(QOpenGLContext *root, QOffscreenSurface *surface, std::function<void()> frameReady,
                const std::atomic<bool> *shuttingDown);
    ~DrawContext() override;

    void Present() override;
    void MakeCurrent() override;
    void DoneCurrent() override;
    void SetFramebuffer(ref_ptr<dp::BaseFramebuffer> framebuffer) override;
    void Resize(uint32_t w, uint32_t h) override;

    // Called on the Qt Quick render side.
    bool acquireFrame();
    unsigned textureHandle() const;
    QSize textureSize() const;
    QRectF textureRect() const { return m_acquiredRect; }

private:
    QOffscreenSurface *m_surface;
    std::unique_ptr<QOpenGLContext> m_ctx;
    std::function<void()> m_frameReady;
    const std::atomic<bool> *m_shuttingDown;
    std::unique_ptr<Framebuffer> m_front, m_back, m_acquired;
    QRectF m_frameRect, m_acquiredRect;
    bool m_frameUpdated = false;
    std::atomic<bool> m_available{false};
    int m_width = 0;
    int m_height = 0;
    std::mutex m_mutex;
};

class UploadContext : public dp::OGLContext
{
public:
    UploadContext(QOpenGLContext *root, QOffscreenSurface *surface);
    ~UploadContext() override;
    void Present() override {}
    void MakeCurrent() override;
    void DoneCurrent() override;
    void SetFramebuffer(ref_ptr<dp::BaseFramebuffer>) override {}

private:
    QOffscreenSurface *m_surface;
    std::unique_ptr<QOpenGLContext> m_ctx;
};

class ContextFactory : public dp::GraphicsContextFactory
{
public:
    ContextFactory(QOpenGLContext *root, std::function<void()> frameReady);
    ~ContextFactory() override;

    dp::GraphicsContext *GetDrawContext() override;
    dp::GraphicsContext *GetResourcesUploadContext() override;
    bool IsDrawContextCreated() const override { return m_draw != nullptr; }
    bool IsUploadContextCreated() const override { return m_upload != nullptr; }

    void prepareToShutdown() { m_shuttingDown = true; }
    DrawContext *draw() const { return m_shuttingDown ? nullptr : m_draw.get(); }

private:
    QOpenGLContext *m_root;
    std::function<void()> m_frameReady;
    std::unique_ptr<QOffscreenSurface> m_drawSurface, m_uploadSurface;
    std::unique_ptr<DrawContext> m_draw;
    std::unique_ptr<UploadContext> m_upload;
    std::atomic<bool> m_shuttingDown{false};
};
