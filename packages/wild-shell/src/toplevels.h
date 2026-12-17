// Open app windows, from the compositor's wlr-foreign-toplevel-management.
// Feeds Recent apps and tells the shell when an app has a window on screen.
#pragma once

#include <QAbstractListModel>
#include <QtWaylandClient/QWaylandClientExtension>

#include "qwayland-wlr-foreign-toplevel-management-unstable-v1.h"
#include "qwayland-wlr-screencopy-unstable-v1.h"

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>

class Toplevel;
class ShellState;

class ToplevelManager
    : public QWaylandClientExtensionTemplate<ToplevelManager>,
      public QtWayland::zwlr_foreign_toplevel_manager_v1
{
    Q_OBJECT
public:
    ToplevelManager();

signals:
    void toplevelAdded(Toplevel *toplevel);

protected:
    void zwlr_foreign_toplevel_manager_v1_toplevel(struct ::zwlr_foreign_toplevel_handle_v1 *handle) override;
};

class Toplevel : public QObject, public QtWayland::zwlr_foreign_toplevel_handle_v1
{
    Q_OBJECT
public:
    explicit Toplevel(struct ::zwlr_foreign_toplevel_handle_v1 *handle);
    ~Toplevel() override;

    QString appId;
    QString title;
    bool activated = false;
    bool minimized = false;
    bool fullscreen = false;
    // The last picture of the window, for Recent apps.
    int thumbnailSerial = 0;

    void activate();
    void requestClose();

signals:
    void changed();
    void closed();

protected:
    void zwlr_foreign_toplevel_handle_v1_title(const QString &title) override;
    void zwlr_foreign_toplevel_handle_v1_app_id(const QString &appId) override;
    void zwlr_foreign_toplevel_handle_v1_state(wl_array *state) override;
    void zwlr_foreign_toplevel_handle_v1_done() override;
    void zwlr_foreign_toplevel_handle_v1_closed() override;
};

// Most recently used first, like the design's Recent apps.
class ToplevelModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString activeAppId READ activeAppId NOTIFY activeChanged)
    // The window in front is fullscreen: the shell's bars must get out of
    // the way so the compositor can scan it out directly.
    Q_PROPERTY(bool activeFullscreen READ activeFullscreen NOTIFY activeChanged)
public:
    enum Roles { AppIdRole = Qt::UserRole + 1, TitleRole, ActivatedRole, ThumbnailRole };

    explicit ToplevelModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_toplevels.size(); }
    QString activeAppId() const;
    bool activeFullscreen() const;

    Q_INVOKABLE void activate(int row);
    Q_INVOKABLE bool activateApp(const QString &appId);
    Q_INVOKABLE void close(int row);
    Q_INVOKABLE void closeAll();
    Q_INVOKABLE bool hasApp(const QString &appId) const;
    // Every window's app, most recently used first (one entry per window).
    Q_INVOKABLE QStringList appIds() const;
    // Asks the compositor for a fresh picture of every window (Phoc's
    // private thumbnail request); each arrives through the thumbnail role.
    Q_INVOKABLE void refreshThumbnails();

    void setShellState(ShellState *shellState) { m_shellState = shellState; }
    QImage thumbnail(const QString &id) const;

signals:
    void countChanged();
    void activeChanged();
    void appMapped(const QString &appId);

private:
    void add(Toplevel *toplevel);
    void moveToFront(Toplevel *toplevel);

    ToplevelManager *m_manager;
    ShellState *m_shellState = nullptr;
    mutable QMutex m_thumbLock;
    QHash<QString, QImage> m_thumbs;
    QList<Toplevel *> m_toplevels;
};

// One window picture from Phoc: it says what buffer it wants, the shell
// hands it shared memory, and the pixels arrive in that memory.
class ThumbnailFrame : public QObject, public QtWayland::zwlr_screencopy_frame_v1
{
    Q_OBJECT
public:
    explicit ThumbnailFrame(struct ::zwlr_screencopy_frame_v1 *frame);
    ~ThumbnailFrame() override;

signals:
    void finished(const QImage &image);

protected:
    void zwlr_screencopy_frame_v1_buffer(uint32_t format, uint32_t width, uint32_t height, uint32_t stride) override;
    void zwlr_screencopy_frame_v1_flags(uint32_t flags) override;
    void zwlr_screencopy_frame_v1_ready(uint32_t, uint32_t, uint32_t) override;
    void zwlr_screencopy_frame_v1_failed() override;

private:
    void release();

    uint32_t m_format = 0;
    int m_width = 0;
    int m_height = 0;
    int m_stride = 0;
    bool m_yInvert = false;
    void *m_data = nullptr;
    size_t m_size = 0;
    struct ::wl_buffer *m_buffer = nullptr;
};

// image://thumbnail/<id>: the pictures ToplevelModel keeps.
class ThumbnailProvider : public QQuickImageProvider
{
public:
    explicit ThumbnailProvider(ToplevelModel *model)
        : QQuickImageProvider(QQuickImageProvider::Image), m_model(model) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;

private:
    ToplevelModel *m_model;
};
