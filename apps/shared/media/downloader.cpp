#include "downloader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkReply>
#include <QStandardPaths>
#include <QThreadPool>
#include <QUrlQuery>

extern "C" {
#include <libavformat/avformat.h>
}

namespace {
// Under the megabyte some streams allow per range request (see
// streamserver.cpp).
constexpr qint64 kChunk = 896 * 1024;

QString extensionFor(const QVariantMap &s, bool audio)
{
    const QString mime = s.value("mime").toString();
    if (audio) {
        return mime.contains("webm") ? "webm" : "m4a";
    }
    return mime.contains("webm") ? "webm" : "mp4";
}
} // namespace

Downloader::Downloader(QObject *parent)
    : QObject(parent)
{
}

QVariantList Downloader::active() const
{
    QVariantList out;
    for (const Job *job : m_jobs) {
        qint64 total = 0, done = 0;
        for (const Part &p : job->parts) {
            total += p.size;
            done += p.done;
        }
        QVariantMap m = job->meta;
        m.insert("id", job->id);
        m.insert("fraction", total > 0 ? double(done) / double(total) : 0.0);
        out << m;
    }
    return out;
}

void Downloader::start(const QString &id, const QVariantMap &player, const QString &target, const QVariantMap &meta)
{
    if (m_jobs.contains(id)) {
        return;
    }
    auto *job = new Job;
    job->id = id;
    job->target = target;
    job->meta = meta;
    const QString tmp = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/downloads";
    QDir().mkpath(tmp);
    QDir().mkpath(QFileInfo(target).absolutePath());
    for (const QString which : {QStringLiteral("video"), QStringLiteral("audio")}) {
        const QVariantMap s = player.value(which).toMap();
        if (s.isEmpty()) {
            continue;
        }
        Part p;
        p.url = QUrl(s.value("url").toString());
        p.size = s.value("size").toLongLong();
        if (p.size <= 0) {
            p.size = QUrlQuery(p.url).queryItemValue("clen").toLongLong();
        }
        p.ext = extensionFor(s, which == "audio");
        p.file = tmp + "/" + id + "." + which + "." + p.ext;
        QFile::remove(p.file);
        job->parts << p;
    }
    if (job->parts.isEmpty() || job->parts.first().size <= 0) {
        delete job;
        emit failed(id, tr("Nothing to save"));
        return;
    }
    m_jobs.insert(id, job);
    emit activeChanged();
    next(job);
}

void Downloader::cancel(const QString &id)
{
    Job *job = m_jobs.value(id);
    if (!job) {
        return;
    }
    for (const Part &p : job->parts) {
        QFile::remove(p.file);
    }
    drop(job);
}

void Downloader::next(Job *job)
{
    if (job->current >= job->parts.size()) {
        complete(job);
        return;
    }
    Part &p = job->parts[job->current];
    delete job->out;
    job->out = new QFile(p.file);
    if (!job->out->open(QIODevice::WriteOnly | QIODevice::Append)) {
        fail(job, tr("Cannot write to the phone's storage"));
        return;
    }
    fetchChunk(job);
}

void Downloader::fetchChunk(Job *job)
{
    Part &p = job->parts[job->current];
    if (p.done >= p.size) {
        job->out->close();
        job->current++;
        next(job);
        return;
    }
    const qint64 last = qMin(p.size - 1, p.done + kChunk - 1);
    QNetworkRequest req(p.url);
    req.setRawHeader("Range", QStringLiteral("bytes=%1-%2").arg(p.done).arg(last).toLatin1());
    job->reply = m_net.get(req);
    connect(job->reply, &QNetworkReply::readyRead, this, [this, job] {
        Part &part = job->parts[job->current];
        const QByteArray data = job->reply->readAll();
        part.done += data.size();
        if (job->out->write(data) != data.size()) {
            job->reply->abort();
            fail(job, tr("The phone's storage is full"));
            return;
        }
        qint64 total = 0, done = 0;
        for (const Part &x : job->parts) {
            total += x.size;
            done += x.done;
        }
        const double f = total > 0 ? double(done) / double(total) : 0;
        if (f - job->lastReported >= 0.01) {
            job->lastReported = f;
            emit progress(job->id, f);
            emit activeChanged();
        }
    });
    connect(job->reply, &QNetworkReply::finished, this, [this, job] {
        QNetworkReply *r = job->reply;
        job->reply = nullptr;
        r->deleteLater();
        if (!m_jobs.contains(job->id)) {
            return;
        }
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (r->error() != QNetworkReply::NoError || (status != 206 && status != 200)) {
            fail(job, status == 403 ? tr("The link expired; try again") : tr("The download stopped"));
            return;
        }
        fetchChunk(job);
    });
}

void Downloader::complete(Job *job)
{
    delete job->out;
    job->out = nullptr;
    QString path;
    if (job->parts.size() == 1) {
        path = job->target + "." + job->parts.first().ext;
        QFile::remove(path);
        if (!QFile::rename(job->parts.first().file, path) && !QFile::copy(job->parts.first().file, path)) {
            fail(job, tr("Cannot write to the phone's storage"));
            return;
        }
        QFile::remove(job->parts.first().file);
        const QString id = job->id;
        const QVariantMap meta = job->meta;
        drop(job);
        emit finished(id, path, meta);
        return;
    }
    // Putting the two streams together reads and writes the whole file;
    // off the GUI thread so the app stays smooth.
    path = job->target + ".mkv";
    QStringList inputs;
    for (const Part &p : job->parts) {
        inputs << p.file;
    }
    const QString id = job->id;
    const QVariantMap meta = job->meta;
    QThreadPool::globalInstance()->start([this, inputs, path, id, meta] {
        const QString err = remux(inputs, path);
        for (const QString &f : inputs) {
            QFile::remove(f);
        }
        QMetaObject::invokeMethod(this, [this, err, path, id, meta] {
            if (Job *j = m_jobs.value(id)) {
                drop(j);
            }
            if (err.isEmpty()) {
                emit finished(id, path, meta);
            } else {
                QFile::remove(path);
                emit failed(id, err);
            }
        }, Qt::QueuedConnection);
    });
}

void Downloader::fail(Job *job, const QString &message)
{
    const QString id = job->id;
    for (const Part &p : job->parts) {
        QFile::remove(p.file);
    }
    drop(job);
    emit failed(id, message);
}

void Downloader::drop(Job *job)
{
    if (job->reply) {
        QNetworkReply *r = job->reply;
        job->reply = nullptr;
        r->abort();
    }
    m_jobs.remove(job->id);
    delete job->out;
    delete job;
    emit activeChanged();
}

QString remux(const QStringList &inputs, const QString &output)
{
    AVFormatContext *out = nullptr;
    const QByteArray outName = QFile::encodeName(output);
    if (avformat_alloc_output_context2(&out, nullptr, "matroska", outName.constData()) < 0 || !out) {
        return QObject::tr("Cannot make the video file");
    }
    QList<AVFormatContext *> ins;
    QList<QList<int>> maps;
    QString error;
    auto cleanup = [&] {
        for (AVFormatContext *in : ins) {
            avformat_close_input(&in);
        }
        if (out->pb) {
            avio_closep(&out->pb);
        }
        avformat_free_context(out);
    };
    for (const QString &input : inputs) {
        AVFormatContext *in = nullptr;
        const QByteArray name = QFile::encodeName(input);
        if (avformat_open_input(&in, name.constData(), nullptr, nullptr) < 0
            || avformat_find_stream_info(in, nullptr) < 0) {
            cleanup();
            return QObject::tr("The downloaded file is damaged");
        }
        ins << in;
        QList<int> map;
        for (unsigned i = 0; i < in->nb_streams; i++) {
            const AVCodecParameters *par = in->streams[i]->codecpar;
            if (par->codec_type != AVMEDIA_TYPE_VIDEO && par->codec_type != AVMEDIA_TYPE_AUDIO) {
                map << -1;
                continue;
            }
            AVStream *s = avformat_new_stream(out, nullptr);
            avcodec_parameters_copy(s->codecpar, par);
            s->codecpar->codec_tag = 0;
            s->time_base = in->streams[i]->time_base;
            map << s->index;
        }
        maps << map;
    }
    if (avio_open(&out->pb, outName.constData(), AVIO_FLAG_WRITE) < 0 || avformat_write_header(out, nullptr) < 0) {
        cleanup();
        return QObject::tr("Cannot write to the phone's storage");
    }
    // Interleave by time: always take the next packet from the input that
    // is furthest behind, so the file plays smoothly from the start.
    AVPacket *pkt = av_packet_alloc();
    QList<AVPacket *> pending(ins.size(), nullptr);
    QList<bool> done(ins.size(), false);
    while (true) {
        int pick = -1;
        double best = 0;
        for (int i = 0; i < ins.size(); i++) {
            if (done[i]) {
                continue;
            }
            if (!pending[i]) {
                AVPacket *p = av_packet_alloc();
                if (av_read_frame(ins[i], p) < 0) {
                    av_packet_free(&p);
                    done[i] = true;
                    continue;
                }
                pending[i] = p;
            }
            const AVRational tb = ins[i]->streams[pending[i]->stream_index]->time_base;
            const int64_t ts = pending[i]->dts != AV_NOPTS_VALUE ? pending[i]->dts : pending[i]->pts;
            const double t = ts == AV_NOPTS_VALUE ? 0 : ts * av_q2d(tb);
            if (pick < 0 || t < best) {
                pick = i;
                best = t;
            }
        }
        if (pick < 0) {
            break;
        }
        AVPacket *p = pending[pick];
        pending[pick] = nullptr;
        const int target = maps[pick].value(p->stream_index, -1);
        if (target >= 0) {
            av_packet_rescale_ts(p, ins[pick]->streams[p->stream_index]->time_base, out->streams[target]->time_base);
            p->stream_index = target;
            p->pos = -1;
            if (av_interleaved_write_frame(out, p) < 0) {
                error = QObject::tr("Cannot write to the phone's storage");
                av_packet_free(&p);
                break;
            }
        }
        av_packet_free(&p);
    }
    for (AVPacket *p : pending) {
        if (p) {
            av_packet_free(&p);
        }
    }
    av_packet_free(&pkt);
    av_write_trailer(out);
    cleanup();
    return error;
}
