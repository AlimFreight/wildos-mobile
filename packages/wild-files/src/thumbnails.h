// image://thumb/<path>: small copies of pictures for the file lists, made
// off the UI thread and kept in ~/.cache/wildos/files so a folder of
// photos scrolls smoothly the second time too.
#pragma once

#include <QQuickAsyncImageProvider>
#include <QThreadPool>

class ThumbnailProvider : public QQuickAsyncImageProvider
{
public:
    ThumbnailProvider();
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    QThreadPool m_pool;
    QString m_cacheDir;
};
