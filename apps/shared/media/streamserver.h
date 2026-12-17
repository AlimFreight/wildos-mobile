#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTcpServer>
#include <QVariantMap>

// A small HTTP server on 127.0.0.1, inside the app's sandbox, between Qt
// Multimedia (FFmpeg) and YouTube's servers.
//
// Why: YouTube serves video and sound as separate files (adaptive streams),
// and Qt's MediaPlayer plays one URL. The server writes a DASH manifest
// naming both, which FFmpeg's DASH reader plays as one presentation, and it
// fetches each file in ranged pieces under a megabyte, the way YouTube's
// own players do, because one long request for a whole file is throttled or
// cut off.
class StreamServer : public QObject
{
    Q_OBJECT
public:
    explicit StreamServer(QObject *parent = nullptr);
    static StreamServer *instance();

    // Takes an "ok" reply of the engine's player call; returns the URL to
    // give MediaPlayer, or an empty string when there is nothing playable.
    Q_INVOKABLE QString prepare(const QVariantMap &player);

    struct Source {
        QUrl url;
        qint64 size = 0;
        QByteArray mime;
    };
    Source source(const QString &key, const QString &which) const;
    QByteArray manifest(const QString &key) const { return m_manifests.value(key); }
    QNetworkAccessManager *network() { return &m_net; }

signals:
    // A source stopped answering (403 when its address expired, 404 when it
    // was taken down); the app fetches a new player and prepares again.
    void sourceFailed(const QString &key, int status);

private:
    void accept();
    QTcpServer m_server;
    QNetworkAccessManager m_net;
    QHash<QString, QHash<QString, Source>> m_sources;
    QHash<QString, QByteArray> m_manifests;
    QStringList m_order;
};
