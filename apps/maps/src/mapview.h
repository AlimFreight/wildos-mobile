#pragma once

#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

#include <memory>

class ContextFactory;
class Framework;

// The full-screen map: CoMaps' renderer drawn into Qt Quick. Touch and
// mouse go straight to the engine, which does its own pan, pinch, fling
// and tap detection, so the map feels like CoMaps on any phone.
class MapView : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    // The part of the map not covered by sheets and cards, in item
    // coordinates; the engine keeps the selection and route inside it.
    Q_PROPERTY(QRectF visibleArea READ visibleArea WRITE setVisibleArea NOTIFY visibleAreaChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
public:
    explicit MapView(QQuickItem *parent = nullptr);
    ~MapView() override;

    QRectF visibleArea() const { return m_visibleArea; }
    void setVisibleArea(const QRectF &r);
    bool ready() const { return m_engineCreated; }

    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();

signals:
    void visibleAreaChanged();
    void readyChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void touchEvent(QTouchEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;

private:
    void createEngine();
    void applyVisibleArea();
    void sendMouse(QMouseEvent *e, int type);
    qreal ratio() const;

    Framework &m_fw;
    std::unique_ptr<ContextFactory> m_factory;
    bool m_engineCreated = false;
    bool m_firstFrameShown = false;
    unsigned m_texture = 0;
    QSize m_textureSize;
    QRectF m_visibleArea;
};
