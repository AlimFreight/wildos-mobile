#include "windowcontrol.h"

#include <QGuiApplication>
#include <QQuickWindow>
#include <QWindow>
#include <functional>
#include <utility>
#include <qpa/qplatformnativeinterface.h>

class WindowControlManager
    : public QWaylandClientExtensionTemplate<WindowControlManager>,
      public QtWayland::wild_surface_control_manager_v1
{
public:
    // Version 2 adds the system gestures; Qt binds the lower of this and
    // what the compositor offers.
    WindowControlManager() : QWaylandClientExtensionTemplate<WindowControlManager>(2)
    {
        initialize();
    }

    std::function<void(uint32_t, const QString &)> onBackSent;
    std::function<void(qreal, qreal)> onWakeDoubleTap;

protected:
    void wild_surface_control_manager_v1_back_sent(uint32_t key, const QString &appId) override
    {
        if (onBackSent) {
            onBackSent(key, appId);
        }
    }
    void wild_surface_control_manager_v1_wake_double_tap(wl_fixed_t x, wl_fixed_t y) override
    {
        if (onWakeDoubleTap) {
            onWakeDoubleTap(wl_fixed_to_double(x), wl_fixed_to_double(y));
        }
    }
};

// Swipes in from the side edges, taken from the app by the compositor.
class EdgeSwipe : public QtWayland::wild_edge_swipe_v1
{
public:
    EdgeSwipe(struct ::wild_edge_swipe_v1 *object, WindowControl *control)
        : QtWayland::wild_edge_swipe_v1(object), m_control(control) {}
    ~EdgeSwipe() override { destroy(); }

protected:
    void wild_edge_swipe_v1_begin(uint32_t edge, uint32_t, wl_fixed_t x, wl_fixed_t y,
                                  const QString &appId) override
    {
        emit m_control->backBegin(edge == edge_right ? "right" : "left", wl_fixed_to_double(x),
                                  wl_fixed_to_double(y), appId);
    }
    void wild_edge_swipe_v1_motion(uint32_t, wl_fixed_t x, wl_fixed_t y) override
    {
        emit m_control->backMove(wl_fixed_to_double(x), wl_fixed_to_double(y));
    }
    void wild_edge_swipe_v1_end(uint32_t, wl_fixed_t x, wl_fixed_t y) override
    {
        emit m_control->backEnd(wl_fixed_to_double(x), wl_fixed_to_double(y));
    }
    void wild_edge_swipe_v1_cancel() override { emit m_control->backCancel(); }

private:
    WindowControl *m_control;
};

class SurfaceControl : public QtWayland::wild_surface_control_v1
{
public:
    explicit SurfaceControl(struct ::wild_surface_control_v1 *control)
        : QtWayland::wild_surface_control_v1(control) {}
    ~SurfaceControl() override { destroy(); }

    QRectF geometry;
    bool closed = false;
    std::function<void()> onGeometry;

protected:
    void wild_surface_control_v1_geometry(int32_t x, int32_t y, int32_t w, int32_t h) override
    {
        geometry = QRectF(x, y, w, h);
        if (onGeometry) {
            onGeometry();
        }
    }
    void wild_surface_control_v1_closed() override { closed = true; }
};

class LayerControl : public SurfaceControl
{
public:
    using SurfaceControl::SurfaceControl;
    // Qt makes a new wl_surface each time a window is shown again, so a
    // control is only good for the surface it was made for.
    struct ::wl_surface *surface = nullptr;
};

// One app window, as foreign toplevel management describes it, plus its
// control once the shell first touches it.
class ControlledToplevel : public QObject, public QtWayland::zwlr_foreign_toplevel_handle_v1
{
public:
    explicit ControlledToplevel(struct ::zwlr_foreign_toplevel_handle_v1 *handle)
        : QtWayland::zwlr_foreign_toplevel_handle_v1(handle) {}
    ~ControlledToplevel() override
    {
        delete control;
        destroy();
    }

    QString appId;
    bool activated = false;
    bool pendingActivated = false;
    SurfaceControl *control = nullptr;
    std::function<void(ControlledToplevel *)> onClosed;

protected:
    void zwlr_foreign_toplevel_handle_v1_app_id(const QString &value) override { appId = value; }
    void zwlr_foreign_toplevel_handle_v1_state(wl_array *state) override
    {
        pendingActivated = false;
        const auto *begin = static_cast<const uint32_t *>(state->data);
        const auto *end = begin + state->size / sizeof(uint32_t);
        for (const auto *s = begin; s != end; ++s) {
            if (*s == state_activated) {
                pendingActivated = true;
            }
        }
    }
    void zwlr_foreign_toplevel_handle_v1_done() override { activated = pendingActivated; }
    void zwlr_foreign_toplevel_handle_v1_closed() override
    {
        if (onClosed) {
            onClosed(this);
        }
    }
};

// The shell's own binding of foreign toplevel management, so this class
// needs nothing from ToplevelModel.
class ToplevelWatcher
    : public QWaylandClientExtensionTemplate<ToplevelWatcher>,
      public QtWayland::zwlr_foreign_toplevel_manager_v1
{
public:
    ToplevelWatcher() : QWaylandClientExtensionTemplate<ToplevelWatcher>(3) { initialize(); }
    ~ToplevelWatcher() override { qDeleteAll(toplevels); }

    QList<ControlledToplevel *> toplevels;

protected:
    void zwlr_foreign_toplevel_manager_v1_toplevel(struct ::zwlr_foreign_toplevel_handle_v1 *handle) override
    {
        auto *toplevel = new ControlledToplevel(handle);
        toplevel->onClosed = [this](ControlledToplevel *t) {
            toplevels.removeAll(t);
            delete t;
        };
        toplevels.append(toplevel);
    }
};

WindowControl::WindowControl(QObject *parent)
    : QObject(parent)
    , m_manager(new WindowControlManager)
    , m_toplevels(new ToplevelWatcher)
{
    m_manager->setParent(this);
    m_toplevels->setParent(this);
    connect(m_manager, &WindowControlManager::activeChanged, this, &WindowControl::availableChanged);
    m_manager->onBackSent = [this](uint32_t key, const QString &appId) {
        emit backSent(key == WindowControlManager::back_key_escape ? "escape" : "back", appId);
    };
    m_manager->onWakeDoubleTap = [this](qreal x, qreal y) { emit wakeDoubleTap(x, y); };
}

bool WindowControl::gesturesAvailable() const
{
    return m_manager->isActive() && m_manager->QtWayland::wild_surface_control_manager_v1::version() >= 2;
}

void WindowControl::setBackEdges(qreal left, qreal right)
{
    if (!gesturesAvailable()) {
        return;
    }
    if (!m_edgeSwipe) {
        m_edgeSwipe = new EdgeSwipe(m_manager->get_edge_swipe(), this);
    }
    m_edgeSwipe->set_widths(wl_fixed_from_double(left), wl_fixed_from_double(right));
}

void WindowControl::sendBack()
{
    if (gesturesAvailable()) {
        m_manager->send_back(nullptr);
    }
}

WindowControl::~WindowControl()
{
    delete m_edgeSwipe;
    if (m_transaction) {
        wild_surface_transaction_v1_destroy(m_transaction);
    }
    qDeleteAll(m_layerControls);
}

bool WindowControl::available() const
{
    return m_manager->isActive();
}

ControlledToplevel *WindowControl::toplevelFor(const QString &appId)
{
    ControlledToplevel *found = nullptr;
    for (auto *t : std::as_const(m_toplevels->toplevels)) {
        if (t->appId == appId) {
            found = t;
            if (t->activated) {
                break;
            }
        }
    }
    return found;
}

struct ::wild_surface_control_v1 *WindowControl::controlFor(const QString &appId)
{
    if (!available()) {
        return nullptr;
    }
    auto *toplevel = toplevelFor(appId);
    if (!toplevel) {
        return nullptr;
    }
    if (!toplevel->control) {
        toplevel->control = new SurfaceControl(m_manager->get_toplevel_control(toplevel->object()));
        toplevel->control->onGeometry = [this, appId] { emit geometryChanged(appId); };
    }
    return toplevel->control->closed ? nullptr : toplevel->control->object();
}

struct ::wild_surface_control_v1 *WindowControl::layerControlFor(QWindow *window)
{
    if (!available() || !window) {
        return nullptr;
    }
    auto *native = QGuiApplication::platformNativeInterface();
    auto *surface = static_cast<struct ::wl_surface *>(native->nativeResourceForWindow("surface", window));
    if (!surface) {
        return nullptr;
    }
    if (auto *control = m_layerControls.value(window)) {
        if (control->surface == surface && !control->closed) {
            return control->object();
        }
        delete m_layerControls.take(window);
    } else {
        connect(window, &QObject::destroyed, this, [this, window] { delete m_layerControls.take(window); });
    }
    auto *control = new LayerControl(m_manager->get_layer_control(surface));
    control->surface = surface;
    m_layerControls.insert(window, control);
    return control->object();
}

struct ::wild_surface_transaction_v1 *WindowControl::transaction()
{
    if (!m_transaction) {
        m_transaction = m_manager->create_transaction();
    }
    return m_transaction;
}

QRectF WindowControl::geometry(const QString &appId)
{
    controlFor(appId);
    auto *toplevel = toplevelFor(appId);
    return toplevel && toplevel->control ? toplevel->control->geometry : QRectF();
}

void WindowControl::setWindow(const QString &appId, qreal x, qreal y, qreal scale, qreal radius,
                              qreal opacity)
{
    auto *control = controlFor(appId);
    if (!control) {
        return;
    }
    auto *t = transaction();
    wild_surface_transaction_v1_set_position(t, control, wl_fixed_from_double(x), wl_fixed_from_double(y));
    wild_surface_transaction_v1_set_scale(t, control, wl_fixed_from_double(qBound(0.01, scale, 4.0)));
    wild_surface_transaction_v1_set_corner_radius(t, control, wl_fixed_from_double(qMax(0.0, radius)));
    wild_surface_transaction_v1_set_opacity(t, control, wl_fixed_from_double(qBound(0.0, opacity, 1.0)));
}

void WindowControl::setCrop(const QString &appId, const QRectF &crop)
{
    if (auto *control = controlFor(appId)) {
        wild_surface_transaction_v1_set_crop(transaction(), control,
                                             wl_fixed_from_double(crop.x()), wl_fixed_from_double(crop.y()),
                                             wl_fixed_from_double(qMax(0.0, crop.width())),
                                             wl_fixed_from_double(qMax(0.0, crop.height())));
    }
}

void WindowControl::setVisible(const QString &appId, bool visible)
{
    if (auto *control = controlFor(appId)) {
        wild_surface_transaction_v1_set_visible(transaction(), control, visible ? 1 : 0);
    }
}

void WindowControl::placeAbove(const QString &appId, QWindow *shellWindow)
{
    if (auto *control = controlFor(appId)) {
        wild_surface_transaction_v1_place_above(transaction(), control, layerControlFor(shellWindow));
    }
}

void WindowControl::reset(const QString &appId)
{
    auto *toplevel = toplevelFor(appId);
    if (toplevel && toplevel->control && !toplevel->control->closed) {
        wild_surface_transaction_v1_reset(transaction(), toplevel->control->object());
    }
}

void WindowControl::resetAll()
{
    for (auto *toplevel : std::as_const(m_toplevels->toplevels)) {
        if (toplevel->control && !toplevel->control->closed) {
            wild_surface_transaction_v1_reset(transaction(), toplevel->control->object());
        }
    }
}

static struct ::wl_surface *surfaceOf(QWindow *window)
{
    auto *native = QGuiApplication::platformNativeInterface();
    return static_cast<struct ::wl_surface *>(native->nativeResourceForWindow("surface", window));
}

void WindowControl::commit(QWindow *syncWindow)
{
    if (!m_transaction) {
        return;
    }
    auto *transaction = std::exchange(m_transaction, nullptr);
    auto *quick = qobject_cast<QQuickWindow *>(syncWindow);

    if (!quick) {
        wild_surface_transaction_v1_apply(transaction, syncWindow ? surfaceOf(syncWindow) : nullptr);
        if (syncWindow) {
            syncWindow->requestUpdate();
        }
        return;
    }

    {
        QMutexLocker lock(&m_pendingLock);
        if (!m_pending.contains(quick)) {
            // afterSynchronizing runs on the render thread while the GUI
            // thread is blocked, before the frame is drawn and committed.
            connect(quick, &QQuickWindow::afterSynchronizing, this,
                    [this, quick] { applyPending(quick); }, Qt::DirectConnection);
            connect(quick, &QObject::destroyed, this, [this, quick] {
                QMutexLocker lock(&m_pendingLock);
                for (auto *t : m_pending.take(quick)) {
                    wild_surface_transaction_v1_apply(t, nullptr);
                }
            });
        }
        m_pending[quick].append(transaction);
    }
    // Make sure there is a next frame even if nothing in it changed.
    quick->update();
}

void WindowControl::applyPending(QQuickWindow *window)
{
    QList<struct ::wild_surface_transaction_v1 *> transactions;
    {
        QMutexLocker lock(&m_pendingLock);
        auto it = m_pending.find(window);
        if (it == m_pending.end() || it->isEmpty()) {
            return;
        }
        transactions.swap(*it);
    }
    auto *surface = surfaceOf(window);
    for (auto *t : std::as_const(transactions)) {
        wild_surface_transaction_v1_apply(t, surface);
    }
}
