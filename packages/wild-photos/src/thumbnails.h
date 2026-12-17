// image://thumb/<path>: small copies of photos and videos for the grids,
// made off the UI thread and kept in ~/.cache/wildos/photos so scrolling
// stays smooth.
#pragma once

#include <QFuture>
#include <QImage>
#include <QMutex>
#include <QPromise>
#include <QQuickAsyncImageProvider>
#include <QSet>
#include <QThreadPool>
#include <QTimer>

#include <memory>

class QMediaPlayer;
class QVideoSink;

// A video's first frame, from Qt Multimedia. The player lives on the GUI
// thread, so the thumbnail threads queue here and wait; one video at a time
// keeps the decoders from piling up while a grid of videos scrolls past.
class FrameGrabber : public QObject
{
public:
    FrameGrabber();

    // From any thread. The future ends with no result when the video gives
    // no frame within the timeout or cannot be read.
    QFuture<QImage> grab(const QString &path);
    // GUI thread, before the thumbnail threads are waited on at exit: ends
    // every wait, since the event loop that would end them has stopped.
    void close();

private:
    struct Job {
        QString path;
        QString stamp;
        std::shared_ptr<QPromise<QImage>> promise;
    };
    void next();
    void done(const QImage &image);

    QMutex m_mutex;
    QList<Job> m_queue;
    QSet<QString> m_failed;
    bool m_closed = false;

    Job m_job;
    QMediaPlayer *m_player = nullptr;
    QVideoSink *m_sink = nullptr;
    QTimer m_timeout;
};

class ThumbnailProvider : public QQuickAsyncImageProvider
{
public:
    ThumbnailProvider();
    ~ThumbnailProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    // Declared first so it outlives the pools, whose threads may wait on it.
    FrameGrabber m_grabber;
    QThreadPool m_pool;
    // Videos have their own threads: a slow first frame never holds up photos.
    QThreadPool m_videoPool;
    QString m_cacheDir;
};
