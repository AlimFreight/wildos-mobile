#include "mapview.h"

#include "glframes.h"
#include "maps.h"

#include "map/framework.hpp"

#include <QElapsedTimer>
#include <QFile>
#include <QLoggingCategory>
#include <QOpenGLContext>
#include <QPointer>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <QTouchEvent>

#include <unistd.h>

// Frames drawn per ten seconds, for measuring what the map costs while it
// is still and while guiding: QT_LOGGING_RULES=wild.maps.frames.info=true
Q_LOGGING_CATEGORY(lcFrames, "wild.maps.frames", QtWarningMsg)

MapView::MapView(QQuickItem *parent) : QQuickItem(parent), m_fw(Maps::framework())
{
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptTouchEvents(true);
}

MapView::~MapView()
{
    if (m_engineCreated) {
        // First, so the draw context frees its framebuffers on drape's
        // thread as the engine lets go of it.
        m_factory->prepareToShutdown();
        m_fw.EnterBackground();
        m_fw.SetRenderingDisabled(true);
        m_fw.DestroyDrapeEngine();
    }
    m_factory.reset();
}

qreal MapView::ratio() const
{
    return window() ? window()->effectiveDevicePixelRatio() : 1.0;
}

void MapView::itemChange(ItemChange change, const ItemChangeData &data)
{
    if (change == ItemSceneChange && data.window) {
        update();
    }
    QQuickItem::itemChange(change, data);
}

// Runs on the GUI thread: main.cpp picks Qt Quick's basic render loop, so
// the engine is created and fed from the one thread CoMaps expects.
void MapView::createEngine()
{
    QOpenGLContext *root = QOpenGLContext::currentContext();
    if (!root || width() <= 0 || height() <= 0) {
        return;
    }
    // Called on drape's render thread. The factory, and with it this
    // callback, goes before the item does.
    m_factory = std::make_unique<ContextFactory>(root, [this] {
        QMetaObject::invokeMethod(this, &QQuickItem::update, Qt::QueuedConnection);
    });

    Framework::DrapeCreationParams p;
    p.m_apiVersion = dp::ApiVersion::OpenGLES3;
    p.m_surfaceWidth = int(width() * ratio());
    p.m_surfaceHeight = int(height() * ratio());
    p.m_visualScale = float(ratio());
    m_fw.CreateDrapeEngine(make_ref(m_factory.get()), std::move(p));
    m_fw.EnterForeground();
    m_engineCreated = true;
    applyVisibleArea();
    emit readyChanged();
    if (Maps *maps = Maps::instance()) {
        maps->mapReady();
    }
}

QSGNode *MapView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    if (!m_engineCreated) {
        createEngine();
        update();
    }
    auto *node = static_cast<QSGSimpleTextureNode *>(old);
    DrawContext *draw = m_factory ? m_factory->draw() : nullptr;
    if (!draw || !draw->acquireFrame()) {
        return node;
    }
    const unsigned tex = draw->textureHandle();
    const QSize size = draw->textureSize();
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        // The framebuffer is bottom up, as OpenGL draws it.
        node->setTextureCoordinatesTransform(QSGSimpleTextureNode::MirrorVertically);
    }
    if (tex != m_texture || size != m_textureSize || !node->texture()) {
        node->setTexture(QNativeInterface::QSGOpenGLTexture::fromNative(tex, window(), size,
                                                                        QQuickWindow::TextureIsOpaque));
        m_texture = tex;
        m_textureSize = size;
    } else {
        node->markDirty(QSGNode::DirtyMaterial);
    }
    node->setRect(boundingRect());
    node->setSourceRect(draw->textureRect());
    if (!m_firstFrameShown) {
        m_firstFrameShown = true;
        // Cold start: from the process starting (before the dynamic linker)
        // to the first map frame handed to Qt Quick.
        QFile stat("/proc/self/stat"), up("/proc/uptime");
        if (stat.open(QIODevice::ReadOnly) && up.open(QIODevice::ReadOnly)) {
            const QList<QByteArray> f = stat.readAll().split(')').last().trimmed().split(' ');
            const double startS = f.value(19).toDouble() / double(sysconf(_SC_CLK_TCK));
            const double nowS = up.readAll().split(' ').first().toDouble();
            qCInfo(lcFrames, "first map frame %.0f ms after the process started", (nowS - startS) * 1000);
        }
    }
    if (lcFrames().isInfoEnabled()) {
        static QElapsedTimer since;
        static int frames = 0;
        if (!since.isValid()) {
            since.start();
        }
        ++frames;
        if (since.elapsed() >= 10000) {
            qCInfo(lcFrames, "%d frames in %lld ms", frames, since.restart());
            frames = 0;
        }
    }
    return node;
}

void MapView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (m_engineCreated && newGeometry.size() != oldGeometry.size()) {
        m_fw.OnSize(int(newGeometry.width() * ratio()), int(newGeometry.height() * ratio()));
        applyVisibleArea();
    }
    update();
}

void MapView::setVisibleArea(const QRectF &r)
{
    if (r == m_visibleArea) {
        return;
    }
    m_visibleArea = r;
    emit visibleAreaChanged();
    applyVisibleArea();
}

void MapView::applyVisibleArea()
{
    if (!m_engineCreated) {
        return;
    }
    QRectF r = m_visibleArea.isEmpty() ? boundingRect() : m_visibleArea.intersected(boundingRect());
    const qreal k = ratio();
    m_fw.SetVisibleViewport(m2::RectD(r.left() * k, r.top() * k, r.right() * k, r.bottom() * k));
}

void MapView::zoomIn()
{
    m_fw.Scale(Framework::SCALE_MAG, true);
}

void MapView::zoomOut()
{
    m_fw.Scale(Framework::SCALE_MIN, true);
}

void MapView::touchEvent(QTouchEvent *e)
{
    if (!m_engineCreated) {
        e->ignore();
        return;
    }
    df::TouchEvent ev;
    switch (e->type()) {
    case QEvent::TouchBegin: ev.SetTouchType(df::TouchEvent::TOUCH_DOWN); break;
    case QEvent::TouchUpdate: ev.SetTouchType(df::TouchEvent::TOUCH_MOVE); break;
    case QEvent::TouchEnd: ev.SetTouchType(df::TouchEvent::TOUCH_UP); break;
    default: ev.SetTouchType(df::TouchEvent::TOUCH_CANCEL); break;
    }
    const qreal k = ratio();
    const auto &points = e->points();
    // A second finger going down or up is a DOWN or UP for that finger
    // alone; the engine tells them apart by the pointer mask.
    uint8_t mask = 0;
    for (int i = 0; i < points.size() && i < 2; ++i) {
        df::Touch t;
        t.m_id = points[i].id();
        t.m_location = m2::PointF(points[i].position().x() * k, points[i].position().y() * k);
        t.m_force = float(points[i].pressure());
        if (i == 0) {
            ev.SetFirstTouch(t);
        } else {
            ev.SetSecondTouch(t);
        }
        const auto state = points[i].state();
        if ((e->type() == QEvent::TouchUpdate) &&
            (state == QEventPoint::Pressed || state == QEventPoint::Released)) {
            mask |= uint8_t(1 << i);
        }
    }
    if (mask) {
        bool released = false;
        for (int i = 0; i < points.size() && i < 2; ++i) {
            if (mask & (1 << i)) {
                released = points[i].state() == QEventPoint::Released;
            }
        }
        ev.SetTouchType(released ? df::TouchEvent::TOUCH_UP : df::TouchEvent::TOUCH_DOWN);
        ev.SetFirstMaskedPointer(mask & 1 ? 0 : 1);
    }
    m_fw.TouchEvent(ev);
    e->accept();
}

void MapView::sendMouse(QMouseEvent *e, int type)
{
    if (!m_engineCreated) {
        return;
    }
    df::TouchEvent ev;
    ev.SetTouchType(df::TouchEvent::ETouchType(type));
    df::Touch t;
    t.m_id = 0;
    t.m_location = m2::PointF(e->position().x() * ratio(), e->position().y() * ratio());
    ev.SetFirstTouch(t);
    m_fw.TouchEvent(ev);
    e->accept();
}

void MapView::mousePressEvent(QMouseEvent *e)
{
    sendMouse(e, df::TouchEvent::TOUCH_DOWN);
}

void MapView::mouseMoveEvent(QMouseEvent *e)
{
    sendMouse(e, df::TouchEvent::TOUCH_MOVE);
}

void MapView::mouseReleaseEvent(QMouseEvent *e)
{
    sendMouse(e, df::TouchEvent::TOUCH_UP);
}

void MapView::mouseDoubleClickEvent(QMouseEvent *e)
{
    // The engine sees the second press itself and zooms in on a double tap.
    sendMouse(e, df::TouchEvent::TOUCH_DOWN);
}

void MapView::wheelEvent(QWheelEvent *e)
{
    if (!m_engineCreated) {
        return;
    }
    const double factor = e->angleDelta().y() / 3.0 / 360.0;
    m_fw.Scale(std::exp(factor), m2::PointD(e->position().x() * ratio(), e->position().y() * ratio()), false);
    e->accept();
}
