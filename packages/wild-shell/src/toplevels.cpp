#include "toplevels.h"

#include "shellstate.h"

#include <QGuiApplication>
#include <QPointer>
#include <QtGui/private/qguiapplication_p.h>
#include <QtWaylandClient/private/qwaylanddisplay_p.h>
#include <QtWaylandClient/private/qwaylandintegration_p.h>
#include <QtWaylandClient/private/qwaylandshm_p.h>
#include <qpa/qplatformnativeinterface.h>

#include <sys/mman.h>
#include <unistd.h>

ToplevelManager::ToplevelManager()
    : QWaylandClientExtensionTemplate<ToplevelManager>(3)
{
    initialize();
}

void ToplevelManager::zwlr_foreign_toplevel_manager_v1_toplevel(struct ::zwlr_foreign_toplevel_handle_v1 *handle)
{
    emit toplevelAdded(new Toplevel(handle));
}

Toplevel::Toplevel(struct ::zwlr_foreign_toplevel_handle_v1 *handle)
    : QtWayland::zwlr_foreign_toplevel_handle_v1(handle)
{
}

Toplevel::~Toplevel()
{
    destroy();
}

void Toplevel::activate()
{
    auto *native = QGuiApplication::platformNativeInterface();
    auto *seat = static_cast<wl_seat *>(native->nativeResourceForIntegration("wl_seat"));
    if (seat) {
        QtWayland::zwlr_foreign_toplevel_handle_v1::activate(seat);
    }
}

void Toplevel::requestClose()
{
    QtWayland::zwlr_foreign_toplevel_handle_v1::close();
}

void Toplevel::zwlr_foreign_toplevel_handle_v1_title(const QString &value)
{
    title = value;
}

void Toplevel::zwlr_foreign_toplevel_handle_v1_app_id(const QString &value)
{
    appId = value;
}

void Toplevel::zwlr_foreign_toplevel_handle_v1_state(wl_array *state)
{
    activated = false;
    minimized = false;
    fullscreen = false;
    const auto *begin = static_cast<const uint32_t *>(state->data);
    const auto *end = begin + state->size / sizeof(uint32_t);
    for (const auto *s = begin; s != end; ++s) {
        if (*s == state_activated) {
            activated = true;
        } else if (*s == state_minimized) {
            minimized = true;
        } else if (*s == state_fullscreen) {
            fullscreen = true;
        }
    }
}

void Toplevel::zwlr_foreign_toplevel_handle_v1_done()
{
    emit changed();
}

void Toplevel::zwlr_foreign_toplevel_handle_v1_closed()
{
    emit closed();
}

ToplevelModel::ToplevelModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_manager(new ToplevelManager)
{
    m_manager->setParent(this);
    connect(m_manager, &ToplevelManager::toplevelAdded, this, &ToplevelModel::add);
}

void ToplevelModel::add(Toplevel *toplevel)
{
    toplevel->setParent(this);
    bool first = true;
    connect(toplevel, &Toplevel::changed, this, [this, toplevel, first]() mutable {
        if (!m_toplevels.contains(toplevel)) {
            // The first "done" carries the app id; only then is it worth showing.
            beginInsertRows({}, 0, 0);
            m_toplevels.prepend(toplevel);
            endInsertRows();
            emit countChanged();
            if (first) {
                first = false;
                emit appMapped(toplevel->appId);
            }
        } else if (toplevel->activated) {
            moveToFront(toplevel);
        } else {
            const int row = m_toplevels.indexOf(toplevel);
            emit dataChanged(index(row), index(row));
        }
        emit activeChanged();
    });
    connect(toplevel, &Toplevel::closed, this, [this, toplevel] {
        const int row = m_toplevels.indexOf(toplevel);
        if (row >= 0) {
            beginRemoveRows({}, row, row);
            m_toplevels.removeAt(row);
            endRemoveRows();
            emit countChanged();
            emit activeChanged();
        }
        toplevel->deleteLater();
    });
}

void ToplevelModel::moveToFront(Toplevel *toplevel)
{
    const int row = m_toplevels.indexOf(toplevel);
    if (row > 0) {
        beginMoveRows({}, row, row, {}, 0);
        m_toplevels.move(row, 0);
        endMoveRows();
    }
    emit dataChanged(index(0), index(0));
}

int ToplevelModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_toplevels.size();
}

QVariant ToplevelModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_toplevels.size()) {
        return {};
    }
    const Toplevel *t = m_toplevels.at(index.row());
    switch (role) {
    case AppIdRole: return t->appId;
    case TitleRole: return t->title;
    case ActivatedRole: return t->activated;
    case ThumbnailRole:
        if (t->thumbnailSerial == 0) {
            return QString();
        }
        // The serial makes QML load the new picture, not its cached one.
        return QStringLiteral("image://thumbnail/%1/%2").arg(quintptr(t), 0, 16).arg(t->thumbnailSerial);
    }
    return {};
}

QHash<int, QByteArray> ToplevelModel::roleNames() const
{
    return {{AppIdRole, "appId"}, {TitleRole, "title"}, {ActivatedRole, "activated"}, {ThumbnailRole, "thumbnail"}};
}

bool ToplevelModel::activeFullscreen() const
{
    for (const Toplevel *t : m_toplevels) {
        if (t->activated) {
            return t->fullscreen;
        }
    }
    return false;
}

QString ToplevelModel::activeAppId() const
{
    for (const Toplevel *t : m_toplevels) {
        if (t->activated) {
            return t->appId;
        }
    }
    return {};
}

void ToplevelModel::activate(int row)
{
    if (row >= 0 && row < m_toplevels.size()) {
        m_toplevels.at(row)->activate();
    }
}

bool ToplevelModel::activateApp(const QString &appId)
{
    for (Toplevel *t : m_toplevels) {
        if (t->appId == appId) {
            t->activate();
            return true;
        }
    }
    return false;
}

bool ToplevelModel::hasApp(const QString &appId) const
{
    for (const Toplevel *t : m_toplevels) {
        if (t->appId == appId) {
            return true;
        }
    }
    return false;
}

QStringList ToplevelModel::appIds() const
{
    QStringList ids;
    for (const Toplevel *t : m_toplevels) {
        ids.append(t->appId);
    }
    return ids;
}

void ToplevelModel::close(int row)
{
    if (row >= 0 && row < m_toplevels.size()) {
        qInfo("closing %s", qPrintable(m_toplevels.at(row)->appId));
        m_toplevels.at(row)->requestClose();
    }
}

void ToplevelModel::closeAll()
{
    for (Toplevel *t : m_toplevels) {
        qInfo("closing %s", qPrintable(t->appId));
        t->requestClose();
    }
}

void ToplevelModel::refreshThumbnails()
{
    if (!m_shellState || !m_shellState->isActive()) {
        return;
    }
    // Phoc scales the picture down to this box, keeping the window's shape:
    // twice the 250 x 520 card, for a sharp picture on a 2x screen.
    const uint maxWidth = 500;
    const uint maxHeight = 1040;
    for (Toplevel *t : std::as_const(m_toplevels)) {
        auto *frame = new ThumbnailFrame(m_shellState->get_thumbnail(t->object(), maxWidth, maxHeight));
        frame->setParent(this);
        QPointer<Toplevel> target(t);
        connect(frame, &ThumbnailFrame::finished, this, [this, target, frame](const QImage &image) {
            frame->deleteLater();
            if (!target || image.isNull()) {
                return;
            }
            {
                QMutexLocker lock(&m_thumbLock);
                m_thumbs.insert(QString::number(quintptr(target.data()), 16), image);
            }
            ++target->thumbnailSerial;
            const int row = m_toplevels.indexOf(target.data());
            if (row >= 0) {
                emit dataChanged(index(row), index(row), {ThumbnailRole});
            }
        });
        connect(t, &Toplevel::closed, this, [this, t] {
            QMutexLocker lock(&m_thumbLock);
            m_thumbs.remove(QString::number(quintptr(t), 16));
        });
    }
}

QImage ToplevelModel::thumbnail(const QString &id) const
{
    QMutexLocker lock(&m_thumbLock);
    return m_thumbs.value(id);
}

QImage ThumbnailProvider::requestImage(const QString &id, QSize *size, const QSize &requested)
{
    Q_UNUSED(requested);
    const QImage image = m_model->thumbnail(id.section('/', 0, 0));
    if (size) {
        *size = image.size();
    }
    return image;
}

ThumbnailFrame::ThumbnailFrame(struct ::zwlr_screencopy_frame_v1 *frame)
    : QtWayland::zwlr_screencopy_frame_v1(frame)
{
}

ThumbnailFrame::~ThumbnailFrame()
{
    release();
    destroy();
}

void ThumbnailFrame::release()
{
    if (m_buffer) {
        wl_buffer_destroy(m_buffer);
        m_buffer = nullptr;
    }
    if (m_data) {
        munmap(m_data, m_size);
        m_data = nullptr;
    }
}

void ThumbnailFrame::zwlr_screencopy_frame_v1_buffer(uint32_t format, uint32_t width, uint32_t height, uint32_t stride)
{
    if (m_buffer) {
        return;
    }
    auto *integration = static_cast<QtWaylandClient::QWaylandIntegration *>(
        QGuiApplicationPrivate::platformIntegration());
    auto *shm = integration->display()->shm();
    if (!shm) {
        emit finished(QImage());
        return;
    }
    m_format = format;
    m_width = int(width);
    m_height = int(height);
    m_stride = int(stride);
    m_size = size_t(stride) * height;
    const int fd = memfd_create("wild-shell-thumbnail", MFD_CLOEXEC);
    if (fd < 0 || ftruncate(fd, off_t(m_size)) < 0) {
        if (fd >= 0) {
            close(fd);
        }
        emit finished(QImage());
        return;
    }
    m_data = mmap(nullptr, m_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (m_data == MAP_FAILED) {
        m_data = nullptr;
        close(fd);
        emit finished(QImage());
        return;
    }
    struct ::wl_shm_pool *pool = wl_shm_create_pool(shm->object(), fd, int32_t(m_size));
    m_buffer = wl_shm_pool_create_buffer(pool, 0, m_width, m_height, m_stride, format);
    wl_shm_pool_destroy(pool);
    close(fd);
    // Phoc describes one shared memory buffer and does not follow it with
    // buffer_done, so copy straight away.
    copy(m_buffer);
}

void ThumbnailFrame::zwlr_screencopy_frame_v1_flags(uint32_t flags)
{
    m_yInvert = flags & flags_y_invert;
}

void ThumbnailFrame::zwlr_screencopy_frame_v1_ready(uint32_t, uint32_t, uint32_t)
{
    QImage::Format format = QImage::Format_Invalid;
    if (m_format == WL_SHM_FORMAT_XRGB8888) {
        format = QImage::Format_RGB32;
    } else if (m_format == WL_SHM_FORMAT_ARGB8888) {
        format = QImage::Format_ARGB32_Premultiplied;
    } else if (m_format == WL_SHM_FORMAT_XBGR8888) {
        format = QImage::Format_RGBX8888;
    } else if (m_format == WL_SHM_FORMAT_ABGR8888) {
        format = QImage::Format_RGBA8888_Premultiplied;
    }
    QImage image;
    if (format != QImage::Format_Invalid && m_data) {
        image = QImage(static_cast<const uchar *>(m_data), m_width, m_height, m_stride, format).copy();
        if (m_yInvert) {
            image.mirror(false, true);
        }
    }
    release();
    emit finished(image);
}

void ThumbnailFrame::zwlr_screencopy_frame_v1_failed()
{
    release();
    emit finished(QImage());
}
