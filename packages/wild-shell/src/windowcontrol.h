// Live app windows under the shell's control, through wild-compositor's
// wild-surface-control-v1 (packages/wild-compositor/protocols). The shell
// moves, scales, rounds and fades the real window in the same frame as its
// own drawing, so gestures track the finger instead of playing a canned
// animation over a screenshot.
//
// QML (singleton WildShell.Backend.WindowControl):
//
//   // every frame of a gesture, on the GUI thread:
//   WindowControl.setWindow(appId, x, y, scale, radius, opacity)
//   WindowControl.commit(homeBarWindow)   // lands with that window's next frame
//
//   // when the gesture ends and the app is back in place:
//   WindowControl.reset(appId); WindowControl.commit(null)
//
// Everything set between two commits is applied together. On Phoc (no
// protocol) `available` is false and every call does nothing, so callers
// keep their current fallback.
#pragma once

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QtWaylandClient/QWaylandClientExtension>

#include "qwayland-wild-surface-control-v1.h"
#include "qwayland-wlr-foreign-toplevel-management-unstable-v1.h"

class QQuickWindow;
class QWindow;
class WindowControlManager;
class ControlledToplevel;

class WindowControl : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    // Version 2: the side edges for Back, send_back and tap to wake.
    Q_PROPERTY(bool gesturesAvailable READ gesturesAvailable NOTIFY availableChanged)
public:
    explicit WindowControl(QObject *parent = nullptr);
    ~WindowControl() override;

    bool available() const;
    bool gesturesAvailable() const;

    // Claims swipes in from the side edges over apps (widths in layout
    // units, 0 for off); they arrive as backBegin, backMove, backEnd.
    Q_INVOKABLE void setBackEdges(qreal left, qreal right);
    // Back (or Escape for a menu or dialog) to the focused app window.
    Q_INVOKABLE void sendBack();

    // The window's own rectangle (where it sits with nothing set), in screen
    // coordinates. Empty until the compositor has said.
    Q_INVOKABLE QRectF geometry(const QString &appId);

    // Top-left of the window's content at (x, y), scaled about that corner.
    Q_INVOKABLE void setWindow(const QString &appId, qreal x, qreal y, qreal scale,
                               qreal radius, qreal opacity);
    Q_INVOKABLE void setCrop(const QString &appId, const QRectF &crop);
    Q_INVOKABLE void setVisible(const QString &appId, bool visible);
    // Draws the window straight above one of the shell's layer-shell windows
    // (home, recents), or back among the apps with null.
    Q_INVOKABLE void placeAbove(const QString &appId, QWindow *shellWindow);
    Q_INVOKABLE void reset(const QString &appId);
    Q_INVOKABLE void resetAll();

    // Applies everything set since the last commit. With a shell window the
    // changes land in the same frame as that window's next frame (which this
    // asks Qt to draw); with null, at once.
    Q_INVOKABLE void commit(QWindow *syncWindow);

signals:
    void availableChanged();
    // The window's own rectangle changed (resize, rotation).
    void geometryChanged(const QString &appId);
    // An edge swipe taken from the app ("left" or "right"), in layout
    // coordinates; ends with backEnd or backCancel.
    void backBegin(const QString &edge, qreal x, qreal y, const QString &appId);
    void backMove(qreal x, qreal y);
    void backEnd(qreal x, qreal y);
    void backCancel();
    // Which key send_back delivered: "back" or "escape".
    void backSent(const QString &key, const QString &appId);
    // Two taps while the screen was off (the shell decides whether to wake).
    void wakeDoubleTap(qreal x, qreal y);

private:
    ControlledToplevel *toplevelFor(const QString &appId);
    struct ::wild_surface_control_v1 *controlFor(const QString &appId);
    struct ::wild_surface_control_v1 *layerControlFor(QWindow *window);
    struct ::wild_surface_transaction_v1 *transaction();

    WindowControlManager *m_manager;
    class EdgeSwipe *m_edgeSwipe = nullptr;
    class ToplevelWatcher *m_toplevels;
    QHash<QWindow *, class LayerControl *> m_layerControls;
    struct ::wild_surface_transaction_v1 *m_transaction = nullptr;

    // Transactions committed against a Qt Quick window wait for its next
    // sync and are applied from the render thread just before that frame is
    // drawn and committed, so they land with exactly the frame that shows
    // the state they were made from.
    void applyPending(QQuickWindow *window);
    QMutex m_pendingLock;
    QHash<QQuickWindow *, QList<struct ::wild_surface_transaction_v1 *>> m_pending;
};
