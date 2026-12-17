#include "thumbnails.h"

#include "library.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QMediaPlayer>
#include <QRunnable>
#include <QStandardPaths>
#include <QUrl>
#include <QVideoFrame>
#include <QVideoSink>

#include <utility>

namespace {

// Long enough for a third of a 1080 pixel wide screen.
constexpr int kEdge = 384;
// Longer than any healthy file takes to give its first frame, short enough
// that a broken one does not hold up the videos queued behind it.
constexpr int kGrabMs = 5000;

// Scale so the short side is kEdge: grids crop to squares.
QImage toThumb(const QImage &image)
{
    if (image.isNull()) return image;
    const qreal f = qreal(kEdge) / qMin(image.width(), image.height());
    return f < 1 ? image.scaled((QSizeF(image.size()) * f).toSize(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                 : image;
}

// The camera saves each video's first frame as it records, already turned
// the right way up. Only its own videos: the poster is named after the
// file alone, so a video elsewhere with the same name would take it.
QString cameraPoster(const QString &video)
{
    const QFileInfo fi(video);
    if (fi.absolutePath() != QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + "/Camera") {
        return {};
    }
    // wild-camera's CacheLocation: organisation wildos, application camera.
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
        + "/wildos/camera/posters/" + fi.completeBaseName() + ".jpg";
}

class Response : public QQuickImageResponse, public QRunnable
{
public:
    Response(const QString &path, const QString &cacheDir, FrameGrabber *grabber)
        : m_path(path), m_cacheDir(cacheDir), m_grabber(grabber)
    {
        setAutoDelete(false);
    }

    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    void run() override
    {
        const QFileInfo fi(m_path);
        const QByteArray key = QCryptographicHash::hash(
            (m_path + QString::number(fi.lastModified().toMSecsSinceEpoch()) + QString::number(fi.size())).toUtf8(),
            QCryptographicHash::Sha1).toHex();
        const QString cached = m_cacheDir + "/" + QString::fromLatin1(key) + ".jpg";
        if (m_image.load(cached)) {
            emit finished();
            return;
        }
        m_image = PhotoLibrary::isVideoFile(m_path) ? firstFrame() : readPhoto();
        if (!m_image.isNull()) {
            m_image.save(cached, "jpg", 85);
        }
        emit finished();
    }

private:
    QImage readPhoto() const
    {
        QImageReader reader(m_path);
        reader.setAutoTransform(true);
        QSize size = reader.size();
        if (size.isValid()) {
            const qreal f = qreal(kEdge) / qMin(size.width(), size.height());
            // Scaling happens before the EXIF rotation, so the raw size is right.
            if (f < 1) {
                reader.setScaledSize((QSizeF(size) * f).toSize());
            }
        }
        return reader.read();
    }

    QImage firstFrame() const
    {
        QImage frame;
        const QString poster = cameraPoster(m_path);
        if (!poster.isEmpty()) {
            frame.load(poster);
        }
        if (frame.isNull()) {
            QFuture<QImage> grab = m_grabber->grab(m_path);
            grab.waitForFinished();
            if (grab.resultCount() > 0) {
                frame = grab.result();
            }
        }
        return toThumb(frame);
    }

    QString m_path;
    QString m_cacheDir;
    FrameGrabber *m_grabber;
    QImage m_image;
};

}

FrameGrabber::FrameGrabber()
{
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(kGrabMs);
    connect(&m_timeout, &QTimer::timeout, this, [this] { done({}); });
}

QFuture<QImage> FrameGrabber::grab(const QString &path)
{
    auto promise = std::make_shared<QPromise<QImage>>();
    QFuture<QImage> future = promise->future();
    promise->start();
    // The file's time as well, so a video that failed while it was still
    // being written gets another try once it changes.
    const QString stamp = path + '\n' + QString::number(QFileInfo(path).lastModified().toMSecsSinceEpoch());
    QMutexLocker lock(&m_mutex);
    if (m_closed || m_failed.contains(stamp)) {
        promise->finish();
        return future;
    }
    m_queue.append({path, stamp, promise});
    QMetaObject::invokeMethod(this, &FrameGrabber::next, Qt::QueuedConnection);
    return future;
}

void FrameGrabber::close()
{
    QList<Job> queued;
    {
        QMutexLocker lock(&m_mutex);
        m_closed = true;
        queued.swap(m_queue);
    }
    for (const Job &j : queued) {
        j.promise->finish();
    }
    if (m_job.promise) {
        m_timeout.stop();
        m_player->stop();
        std::exchange(m_job, {}).promise->finish();
    }
}

void FrameGrabber::next()
{
    if (m_job.promise) return;
    {
        QMutexLocker lock(&m_mutex);
        if (m_queue.isEmpty()) return;
        m_job = m_queue.takeFirst();
    }
    if (!m_player) {
        m_player = new QMediaPlayer(this);
        m_sink = new QVideoSink(this);
        // No audio output, so nothing is heard while it decodes.
        m_player->setVideoSink(m_sink);
        connect(m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
            if (m_job.promise && frame.isValid()) done(frame.toImage());
        });
        connect(m_player, &QMediaPlayer::errorOccurred, this, [this] {
            if (m_job.promise) done({});
        });
        connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus s) {
            if (m_job.promise && (s == QMediaPlayer::InvalidMedia || s == QMediaPlayer::EndOfMedia)) done({});
        });
    }
    m_timeout.start();
    m_player->setSource(QUrl::fromLocalFile(m_job.path));
    m_player->play();
}

void FrameGrabber::done(const QImage &image)
{
    m_timeout.stop();
    // Taken first: stopping can hand over one more frame, which must not
    // count for the next video.
    const Job job = std::exchange(m_job, {});
    m_player->stop();
    m_player->setSource({});
    if (image.isNull()) {
        QMutexLocker lock(&m_mutex);
        m_failed.insert(job.stamp);
    } else {
        job.promise->addResult(image);
    }
    job.promise->finish();
    // Queued, so the next video does not start inside the player's signal.
    QMetaObject::invokeMethod(this, &FrameGrabber::next, Qt::QueuedConnection);
}

ThumbnailProvider::ThumbnailProvider()
{
    m_cacheDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/wildos/photos";
    QDir().mkpath(m_cacheDir);
    m_pool.setMaxThreadCount(qMax(2, QThread::idealThreadCount() - 1));
    m_videoPool.setMaxThreadCount(2);
}

ThumbnailProvider::~ThumbnailProvider()
{
    m_grabber.close();
}

QQuickImageResponse *ThumbnailProvider::requestImageResponse(const QString &id, const QSize &)
{
    const QString path = QUrl::fromPercentEncoding(id.toUtf8());
    auto *r = new Response(path, m_cacheDir, &m_grabber);
    (PhotoLibrary::isVideoFile(path) ? m_videoPool : m_pool).start(r);
    return r;
}
