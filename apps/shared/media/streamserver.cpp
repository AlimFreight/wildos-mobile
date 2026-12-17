#include "streamserver.h"

#include <QNetworkReply>
#include <QPointer>
#include <QRandomGenerator>
#include <QTcpSocket>
#include <QUrlQuery>

namespace {

StreamServer *s_instance = nullptr;

// Pieces fetched from YouTube per request. Some streams refuse any range
// over about a megabyte (403, measured November 2026), so stay under it.
constexpr qint64 kChunk = 896 * 1024;
// Stop pulling from the network while this much waits for the player, so
// a paused video does not download to the end.
constexpr qint64 kHighWater = 2 * 1024 * 1024;

// One player connection: parses the request, answers with the asked range,
// and fills it from upstream one chunk at a time.
class Connection : public QObject
{
public:
    Connection(StreamServer *server, QTcpSocket *socket)
        : QObject(socket), m_server(server), m_socket(socket)
    {
        connect(socket, &QTcpSocket::readyRead, this, [this] { readRequest(); });
        connect(socket, &QTcpSocket::bytesWritten, this, [this] { pump(); });
        connect(socket, &QTcpSocket::disconnected, this, [this] {
            if (m_reply) {
                m_reply->abort();
            }
            m_socket->deleteLater();
        });
    }

private:
    void readRequest()
    {
        if (m_started) {
            m_socket->readAll();
            return;
        }
        m_buffer += m_socket->readAll();
        const int end = m_buffer.indexOf("\r\n\r\n");
        if (end < 0) {
            if (m_buffer.size() > 16384) {
                m_socket->abort();
            }
            return;
        }
        m_started = true;
        const QList<QByteArray> lines = m_buffer.left(end).split('\n');
        const QList<QByteArray> first = lines.value(0).trimmed().split(' ');
        const QByteArray method = first.value(0);
        const QString path = QString::fromLatin1(first.value(1));
        QByteArray range;
        for (const QByteArray &line : lines.mid(1)) {
            const int colon = line.indexOf(':');
            if (colon > 0 && line.left(colon).trimmed().toLower() == "range") {
                range = line.mid(colon + 1).trimmed();
            }
        }
        m_head = method == "HEAD";

        const QStringList parts = path.split('/', Qt::SkipEmptyParts);
        if (parts.size() == 2 && parts[0] == "m" && parts[1].endsWith(".mpd")) {
            const QByteArray body = m_server->manifest(parts[1].chopped(4));
            if (body.isEmpty()) {
                return reply(404, "Not Found");
            }
            writeHead(200, "OK", {{"Content-Type", "application/dash+xml"},
                                  {"Content-Length", QByteArray::number(body.size())}});
            if (!m_head) {
                m_socket->write(body);
            }
            return closeWhenWritten();
        }
        if (parts.size() != 3 || parts[0] != "s") {
            return reply(404, "Not Found");
        }
        m_source = m_server->source(parts[1], parts[2]);
        if (m_source.url.isEmpty() || m_source.size <= 0) {
            return reply(404, "Not Found");
        }
        m_key = parts[1];

        qint64 from = 0, to = m_source.size - 1;
        bool partial = false;
        if (range.startsWith("bytes=")) {
            const QList<QByteArray> r = range.mid(6).split(',').value(0).split('-');
            bool okFrom = false, okTo = false;
            const qint64 a = r.value(0).toLongLong(&okFrom);
            const qint64 b = r.value(1).toLongLong(&okTo);
            if (okFrom) {
                from = a;
                if (okTo) {
                    to = qMin(b, m_source.size - 1);
                }
            } else if (okTo) {
                from = qMax<qint64>(0, m_source.size - b);
            }
            partial = true;
        }
        if (from > to || from >= m_source.size) {
            writeHead(416, "Range Not Satisfiable", {{"Content-Range", "bytes */" + QByteArray::number(m_source.size)}});
            return closeWhenWritten();
        }
        m_pos = from;
        m_end = to;
        QList<QPair<QByteArray, QByteArray>> headers = {
            {"Content-Type", m_source.mime},
            {"Content-Length", QByteArray::number(to - from + 1)},
            {"Accept-Ranges", "bytes"}};
        if (partial) {
            headers.append({"Content-Range", QStringLiteral("bytes %1-%2/%3").arg(from).arg(to).arg(m_source.size).toLatin1()});
        }
        writeHead(partial ? 206 : 200, partial ? "Partial Content" : "OK", headers);
        if (m_head) {
            return closeWhenWritten();
        }
        fetch();
    }

    void fetch()
    {
        if (m_pos > m_end) {
            return closeWhenWritten();
        }
        const qint64 last = qMin(m_end, m_pos + kChunk - 1);
        QNetworkRequest req(m_source.url);
        req.setRawHeader("Range", QStringLiteral("bytes=%1-%2").arg(m_pos).arg(last).toLatin1());
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        m_reply = m_server->network()->get(req);
        m_reply->setReadBufferSize(256 * 1024);
        connect(m_reply, &QNetworkReply::readyRead, this, [this] { pump(); });
        connect(m_reply, &QNetworkReply::finished, this, [this] { finished(); });
    }

    void pump()
    {
        if (!m_reply) {
            return;
        }
        const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status && status != 206 && status != 200) {
            return;
        }
        while (m_reply->bytesAvailable() > 0 && m_socket->bytesToWrite() < kHighWater) {
            const QByteArray data = m_reply->read(64 * 1024);
            m_pos += data.size();
            m_socket->write(data);
        }
    }

    void finished()
    {
        QNetworkReply *r = m_reply;
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (r->error() == QNetworkReply::OperationCanceledError) {
            r->deleteLater();
            m_reply = nullptr;
            return;
        }
        if (r->error() != QNetworkReply::NoError || (status != 206 && status != 200)) {
            qWarning("stream %s: upstream answered %d (%s)", qPrintable(m_key), status, qPrintable(r->errorString()));
            emit m_server->sourceFailed(m_key, status);
            r->deleteLater();
            m_reply = nullptr;
            m_socket->abort();
            return;
        }
        // Whatever is left in the reply's buffer goes out as the socket
        // drains; only then the next chunk is asked for.
        if (r->bytesAvailable() > 0) {
            connect(m_socket, &QTcpSocket::bytesWritten, r, [this, r] {
                pump();
                if (r->bytesAvailable() == 0 && m_reply == r) {
                    r->deleteLater();
                    m_reply = nullptr;
                    fetch();
                }
            });
            return;
        }
        r->deleteLater();
        m_reply = nullptr;
        fetch();
    }

    void writeHead(int code, const QByteArray &text, const QList<QPair<QByteArray, QByteArray>> &headers)
    {
        QByteArray out = "HTTP/1.1 " + QByteArray::number(code) + ' ' + text + "\r\nConnection: close\r\n";
        for (const auto &h : headers) {
            out += h.first + ": " + h.second + "\r\n";
        }
        m_socket->write(out + "\r\n");
    }

    void reply(int code, const QByteArray &text)
    {
        writeHead(code, text, {{"Content-Length", "0"}});
        closeWhenWritten();
    }

    void closeWhenWritten()
    {
        if (m_socket->bytesToWrite() == 0) {
            m_socket->disconnectFromHost();
        } else {
            connect(m_socket, &QTcpSocket::bytesWritten, m_socket, [s = m_socket] {
                if (s->bytesToWrite() == 0) {
                    s->disconnectFromHost();
                }
            });
        }
    }

    StreamServer *m_server;
    QTcpSocket *m_socket;
    QPointer<QNetworkReply> m_reply;
    QByteArray m_buffer;
    StreamServer::Source m_source;
    QString m_key;
    qint64 m_pos = 0;
    qint64 m_end = -1;
    bool m_started = false;
    bool m_head = false;
};

qint64 sizeOf(const QVariantMap &s)
{
    const qint64 size = s.value("size").toLongLong();
    if (size > 0) {
        return size;
    }
    return QUrlQuery(QUrl(s.value("url").toString())).queryItemValue("clen").toLongLong();
}

QString xmlEscape(const QString &s)
{
    return s.toHtmlEscaped();
}

} // namespace

StreamServer::StreamServer(QObject *parent)
    : QObject(parent)
{
    s_instance = this;
    connect(&m_server, &QTcpServer::newConnection, this, &StreamServer::accept);
    m_server.listen(QHostAddress::LocalHost, 0);
}

StreamServer *StreamServer::instance()
{
    return s_instance;
}

void StreamServer::accept()
{
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        new Connection(this, socket);
    }
}

StreamServer::Source StreamServer::source(const QString &key, const QString &which) const
{
    return m_sources.value(key).value(which);
}

QString StreamServer::prepare(const QVariantMap &player)
{
    const QVariantMap video = player.value("video").toMap();
    const QVariantMap audio = player.value("audio").toMap();
    if (audio.isEmpty() && video.isEmpty()) {
        return {};
    }
    const QString key = QString::number(QRandomGenerator::global()->generate64(), 36);
    QHash<QString, Source> sources;
    if (!video.isEmpty()) {
        sources.insert("v", {QUrl(video.value("url").toString()), sizeOf(video), video.value("mime").toByteArray()});
    }
    if (!audio.isEmpty()) {
        sources.insert("a", {QUrl(audio.value("url").toString()), sizeOf(audio), audio.value("mime").toByteArray()});
    }
    m_sources.insert(key, sources);
    m_order.append(key);
    // Only the last few presentations stay reachable; older addresses
    // expire at YouTube within hours anyway.
    while (m_order.size() > 4) {
        const QString old = m_order.takeFirst();
        m_sources.remove(old);
        m_manifests.remove(old);
    }

    const QString base = QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort());
    if (video.isEmpty()) {
        return base + "/s/" + key + "/a";
    }

    double seconds = player.value("duration").toDouble();
    if (seconds <= 0) {
        seconds = video.value("duration").toDouble() / 1000.0;
    }
    auto representation = [&](const QString &id, const QVariantMap &s, const QString &extra) {
        QString r = QStringLiteral("      <Representation id=\"%1\" bandwidth=\"%2\" codecs=\"%3\"%4>\n"
                                   "        <BaseURL>%5/s/%6/%1</BaseURL>\n")
                        .arg(id, s.value("bitrate").toString(), xmlEscape(s.value("codecs").toString()), extra, base, key);
        const QString init = s.value("init").toString();
        const QString index = s.value("index").toString();
        if (!index.isEmpty()) {
            r += QStringLiteral("        <SegmentBase indexRange=\"%1\"><Initialization range=\"%2\"/></SegmentBase>\n").arg(index, init);
        }
        return r + "      </Representation>\n";
    };
    QString mpd = QStringLiteral(
                      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                      "<MPD xmlns=\"urn:mpeg:dash:schema:mpd:2011\" type=\"static\" minBufferTime=\"PT2S\" "
                      "profiles=\"urn:mpeg:dash:profile:isoff-on-demand:2011\" mediaPresentationDuration=\"PT%1S\">\n"
                      "  <Period>\n")
                      .arg(seconds, 0, 'f', 3);
    mpd += QStringLiteral("    <AdaptationSet contentType=\"video\" mimeType=\"%1\">\n").arg(video.value("mime").toString());
    mpd += representation("v", video,
                          QStringLiteral(" width=\"%1\" height=\"%2\" frameRate=\"%3\"")
                              .arg(video.value("width").toInt())
                              .arg(video.value("height").toInt())
                              .arg(video.value("fps").toInt()));
    mpd += "    </AdaptationSet>\n";
    if (!audio.isEmpty()) {
        mpd += QStringLiteral("    <AdaptationSet contentType=\"audio\" mimeType=\"%1\">\n").arg(audio.value("mime").toString());
        mpd += representation("a", audio, {});
        mpd += "    </AdaptationSet>\n";
    }
    mpd += "  </Period>\n</MPD>\n";
    m_manifests.insert(key, mpd.toUtf8());
    return base + "/m/" + key + ".mpd";
}
