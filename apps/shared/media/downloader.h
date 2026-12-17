#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QVariantMap>

class QFile;
class QNetworkReply;

// Saves a video or a song to the phone. Each stream is fetched in ranged
// pieces (as StreamServer does), into the cache; a video's picture and
// sound are then put together in one Matroska file with FFmpeg's
// libavformat (no re-encoding) and moved to where it belongs.
class Downloader : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList active READ active NOTIFY activeChanged)
public:
    explicit Downloader(QObject *parent = nullptr);

    QVariantList active() const;

    // player: the engine's player reply. target: the full path of the
    // finished file without its extension; the extension is chosen here.
    Q_INVOKABLE void start(const QString &id, const QVariantMap &player, const QString &target,
                           const QVariantMap &meta = {});
    Q_INVOKABLE void cancel(const QString &id);
    Q_INVOKABLE bool isActive(const QString &id) const { return m_jobs.contains(id); }

signals:
    void activeChanged();
    void progress(const QString &id, double fraction);
    void finished(const QString &id, const QString &path, const QVariantMap &meta);
    void failed(const QString &id, const QString &message);

private:
    struct Part {
        QUrl url;
        qint64 size = 0;
        qint64 done = 0;
        QString file;
        QString ext;
    };
    struct Job {
        QString id;
        QString target;
        QVariantMap meta;
        QList<Part> parts;
        int current = 0;
        QFile *out = nullptr;
        QNetworkReply *reply = nullptr;
        double lastReported = -1;
    };
    void next(Job *job);
    void fetchChunk(Job *job);
    void complete(Job *job);
    void fail(Job *job, const QString &message);
    void drop(Job *job);

    QNetworkAccessManager m_net;
    QHash<QString, Job *> m_jobs;
};

// Copies the streams of every input into one output file without
// re-encoding. Returns an empty string on success, else what went wrong.
QString remux(const QStringList &inputs, const QString &output);
