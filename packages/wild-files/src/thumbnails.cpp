#include "thumbnails.h"

#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QRunnable>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

namespace {

// A row's thumbnail is 40 points; this covers it at three times.
constexpr int kEdge = 160;

class Response : public QQuickImageResponse, public QRunnable
{
public:
    Response(const QString &path, const QString &cacheDir)
        : m_path(path), m_cacheDir(cacheDir)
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
        // The time and size too, so an edited picture gets a new thumbnail.
        const QByteArray key = QCryptographicHash::hash(
            (m_path + QString::number(fi.lastModified().toMSecsSinceEpoch()) + QString::number(fi.size())).toUtf8(),
            QCryptographicHash::Sha1).toHex();
        const QString cached = m_cacheDir + "/" + QString::fromLatin1(key) + ".jpg";
        if (m_image.load(cached)) {
            emit finished();
            return;
        }
        QImageReader reader(m_path);
        reader.setAutoTransform(true);
        const QSize size = reader.size();
        if (size.isValid()) {
            const qreal f = qreal(kEdge) / qMin(size.width(), size.height());
            // Scaling happens before the EXIF rotation, so the raw size is right.
            if (f < 1) {
                reader.setScaledSize((QSizeF(size) * f).toSize());
            }
        }
        m_image = reader.read();
        if (!m_image.isNull()) {
            // JPEG has no transparency: a PNG with see-through parts goes on
            // the row's own colour rather than black.
            if (m_image.hasAlphaChannel()) {
                QImage flat(m_image.size(), QImage::Format_RGB32);
                flat.fill(QColor("#1a1d23"));
                QPainter(&flat).drawImage(0, 0, m_image);
                m_image = flat;
            }
            m_image.save(cached, "jpg", 85);
        }
        emit finished();
    }

private:
    QString m_path;
    QString m_cacheDir;
    QImage m_image;
};

}

ThumbnailProvider::ThumbnailProvider()
{
    m_cacheDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/wildos/files";
    QDir().mkpath(m_cacheDir);
    m_pool.setMaxThreadCount(qMax(2, QThread::idealThreadCount() - 1));
}

QQuickImageResponse *ThumbnailProvider::requestImageResponse(const QString &id, const QSize &)
{
    auto *r = new Response(QUrl::fromPercentEncoding(id.toUtf8()), m_cacheDir);
    m_pool.start(r);
    return r;
}
