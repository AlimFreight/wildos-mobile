#include "videowriter.h"

#include <QMetaObject>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
}

static const AVRational kVideoTime = {1, 90000};

VideoWriter::VideoWriter(QObject *parent)
    : QObject(parent)
{
}

VideoWriter::~VideoWriter()
{
    if (m_thread.joinable()) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_closing = true;
        }
        m_wake.notify_all();
        m_thread.join();
    }
    release();
}

bool VideoWriter::open(const QString &path, QSize size, int rotation, int fps, int bitRate, int audioRate, int audioChannels)
{
    const QByteArray file = path.toUtf8();
    m_rotation = rotation;
    if (avformat_alloc_output_context2(&m_format, nullptr, "mp4", file.constData()) < 0) {
        return false;
    }
    const AVCodec *h264 = avcodec_find_encoder_by_name("libx264");
    if (!h264) {
        h264 = avcodec_find_encoder(AV_CODEC_ID_H264);
    }
    if (!h264) {
        qWarning("wild-camera: no H.264 encoder");
        release();
        return false;
    }
    m_video = avcodec_alloc_context3(h264);
    m_video->width = size.width() & ~1;
    m_video->height = size.height() & ~1;
    m_video->time_base = kVideoTime;
    m_video->framerate = {fps, 1};
    m_video->pix_fmt = AV_PIX_FMT_YUV420P;
    m_video->bit_rate = bitRate;
    m_video->rc_max_rate = bitRate * 3 / 2;
    m_video->rc_buffer_size = bitRate * 2;
    m_video->gop_size = fps;
    // Half the cores: the camera's own work and the viewfinder need the
    // rest, and more threads only made it hotter.
    m_video->thread_count = 4;
    // The conversion below is BT.601 limited range; said so, players do
    // not guess.
    m_video->color_range = AVCOL_RANGE_MPEG;
    m_video->colorspace = AVCOL_SPC_SMPTE170M;
    m_video->color_primaries = AVCOL_PRI_SMPTE170M;
    m_video->color_trc = AVCOL_TRC_SMPTE170M;
    if (m_format->oformat->flags & AVFMT_GLOBALHEADER) {
        m_video->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }
    AVDictionary *options = nullptr;
    av_dict_set(&options, "preset", "veryfast", 0);
    av_dict_set(&options, "profile", "high", 0);
    const int opened = avcodec_open2(m_video, h264, &options);
    av_dict_free(&options);
    if (opened < 0) {
        qWarning("wild-camera: cannot open the H.264 encoder");
        release();
        return false;
    }
    m_videoStream = avformat_new_stream(m_format, nullptr);
    avcodec_parameters_from_context(m_videoStream->codecpar, m_video);
    m_videoStream->time_base = m_video->time_base;

    m_videoFrame = av_frame_alloc();
    m_videoFrame->format = m_video->pix_fmt;
    m_videoFrame->width = m_video->width;
    m_videoFrame->height = m_video->height;
    if (av_frame_get_buffer(m_videoFrame, 0) < 0) {
        release();
        return false;
    }

    if (audioRate > 0 && audioChannels > 0 && !openAudio(audioRate, audioChannels)) {
        qWarning("wild-camera: recording without sound, the AAC encoder would not open");
    }

    if (avio_open(&m_format->pb, file.constData(), AVIO_FLAG_WRITE) < 0 || avformat_write_header(m_format, nullptr) < 0) {
        qWarning("wild-camera: cannot write %s", file.constData());
        release();
        return false;
    }
    m_packet = av_packet_alloc();
    m_thread = std::thread([this] { run(); });
    return true;
}

bool VideoWriter::openAudio(int rate, int channels)
{
    const AVCodec *aac = avcodec_find_encoder(AV_CODEC_ID_AAC);
    if (!aac) {
        return false;
    }
    m_audio = avcodec_alloc_context3(aac);
    m_audio->sample_fmt = AV_SAMPLE_FMT_FLTP;
    m_audio->sample_rate = rate;
    av_channel_layout_default(&m_audio->ch_layout, qBound(1, channels, 2));
    m_audio->bit_rate = channels > 1 ? 160000 : 96000;
    m_audio->time_base = {1, rate};
    if (m_format->oformat->flags & AVFMT_GLOBALHEADER) {
        m_audio->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }
    if (avcodec_open2(m_audio, aac, nullptr) < 0) {
        avcodec_free_context(&m_audio);
        return false;
    }
    m_audioChannels = m_audio->ch_layout.nb_channels;
    m_audioStream = avformat_new_stream(m_format, nullptr);
    avcodec_parameters_from_context(m_audioStream->codecpar, m_audio);
    m_audioStream->time_base = m_audio->time_base;
    m_audioFrame = av_frame_alloc();
    m_audioFrame->format = m_audio->sample_fmt;
    m_audioFrame->nb_samples = m_audio->frame_size;
    m_audioFrame->sample_rate = rate;
    av_channel_layout_copy(&m_audioFrame->ch_layout, &m_audio->ch_layout);
    if (av_frame_get_buffer(m_audioFrame, 0) < 0) {
        return false;
    }
    return true;
}

void VideoWriter::addVideo(const QImage &rgb, qint64 us)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_closing || m_videoQueued >= 2) {
            return;
        }
        m_queue.push_back({rgb, us, {}});
        ++m_videoQueued;
    }
    m_wake.notify_one();
}

void VideoWriter::addAudio(const QByteArray &pcm)
{
    if (!m_audio || pcm.isEmpty()) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_closing) {
            return;
        }
        m_queue.push_back({{}, 0, pcm});
    }
    m_wake.notify_one();
}

bool VideoWriter::busy() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_videoQueued >= 2;
}

void VideoWriter::close()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_closing = true;
    }
    m_wake.notify_all();
}

void VideoWriter::run()
{
    for (;;) {
        Item item;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_wake.wait(lock, [this] { return m_closing || !m_queue.empty(); });
            if (m_queue.empty()) {
                break;
            }
            item = std::move(m_queue.front());
            m_queue.pop_front();
            if (!item.video.isNull()) {
                --m_videoQueued;
            }
        }
        if (!m_ok) {
            continue;
        }
        m_ok = item.video.isNull() ? encodeAudio(item.audio) : encodeVideo(item.video, item.us);
    }
    if (m_ok) {
        m_ok = flush(m_video, m_videoStream, nullptr);
    }
    if (m_ok && m_audio) {
        m_ok = flush(m_audio, m_audioStream, nullptr);
    }
    // A file with no frames in it is no video.
    const bool ok = m_ok && m_lastPts >= 0 && av_write_trailer(m_format) == 0;
    avio_closep(&m_format->pb);
    QMetaObject::invokeMethod(this, [this, ok] { emit finished(ok); }, Qt::QueuedConnection);
}

bool VideoWriter::flush(AVCodecContext *codec, AVStream *stream, AVFrame *frame)
{
    if (avcodec_send_frame(codec, frame) < 0) {
        return frame == nullptr;
    }
    for (;;) {
        const int got = avcodec_receive_packet(codec, m_packet);
        if (got == AVERROR(EAGAIN) || got == AVERROR_EOF) {
            return true;
        }
        if (got < 0) {
            return false;
        }
        av_packet_rescale_ts(m_packet, codec->time_base, stream->time_base);
        m_packet->stream_index = stream->index;
        if (av_interleaved_write_frame(m_format, m_packet) < 0) {
            return false;
        }
    }
}

// Turned upright and converted to 4:2:0 in one pass, each chroma sample
// the mean of its four pixels. BT.601 limited range, as tagged in open().
bool VideoWriter::encodeVideo(const QImage &rgb, qint64 us)
{
    const qint64 pts = us * 9 / 100;
    if (pts <= m_lastPts) {
        return true;
    }
    if (av_frame_make_writable(m_videoFrame) < 0) {
        return false;
    }
    const int sw = rgb.width();
    const int sh = rgb.height();
    const int w = m_videoFrame->width;
    const int h = m_videoFrame->height;
    if ((m_rotation % 180 ? sh : sw) < w || (m_rotation % 180 ? sw : sh) < h) {
        return true;
    }
    const uchar *bits = rgb.constBits();
    const qsizetype stride = rgb.bytesPerLine();
    const int rotation = m_rotation;
    // The source pixel shown at (x, y) once turned clockwise by rotation.
    auto at = [&](int x, int y) {
        int sx = x, sy = y;
        switch (rotation) {
        case 90: sx = y; sy = sh - 1 - x; break;
        case 180: sx = sw - 1 - x; sy = sh - 1 - y; break;
        case 270: sx = sw - 1 - y; sy = x; break;
        }
        return reinterpret_cast<const QRgb *>(bits + sy * stride)[sx];
    };
    uchar *yp = m_videoFrame->data[0];
    uchar *up = m_videoFrame->data[1];
    uchar *vp = m_videoFrame->data[2];
    const int ys = m_videoFrame->linesize[0];
    const int us_ = m_videoFrame->linesize[1];
    const int vs = m_videoFrame->linesize[2];
    for (int y = 0; y < h; y += 2) {
        for (int x = 0; x < w; x += 2) {
            int r = 0, g = 0, b = 0;
            for (int dy = 0; dy < 2; ++dy) {
                for (int dx = 0; dx < 2; ++dx) {
                    const QRgb p = at(x + dx, y + dy);
                    const int pr = qRed(p), pg = qGreen(p), pb = qBlue(p);
                    yp[(y + dy) * ys + x + dx] = uchar(((66 * pr + 129 * pg + 25 * pb + 128) >> 8) + 16);
                    r += pr;
                    g += pg;
                    b += pb;
                }
            }
            r >>= 2;
            g >>= 2;
            b >>= 2;
            up[(y / 2) * us_ + x / 2] = uchar(((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128);
            vp[(y / 2) * vs + x / 2] = uchar(((112 * r - 94 * g - 18 * b + 128) >> 8) + 128);
        }
    }
    m_videoFrame->pts = pts;
    m_lastPts = pts;
    return flush(m_video, m_videoStream, m_videoFrame);
}

bool VideoWriter::encodeAudio(const QByteArray &pcm)
{
    m_pending += pcm;
    const int samples = m_audio->frame_size;
    const qsizetype bytes = qsizetype(samples) * m_audioChannels * 2;
    qsizetype used = 0;
    while (m_pending.size() - used >= bytes) {
        if (av_frame_make_writable(m_audioFrame) < 0) {
            return false;
        }
        const auto *in = reinterpret_cast<const qint16 *>(m_pending.constData() + used);
        for (int c = 0; c < m_audioChannels; ++c) {
            auto *out = reinterpret_cast<float *>(m_audioFrame->data[c]);
            for (int i = 0; i < samples; ++i) {
                out[i] = in[i * m_audioChannels + c] / 32768.0f;
            }
        }
        m_audioFrame->pts = m_audioSamples;
        m_audioSamples += samples;
        used += bytes;
        if (!flush(m_audio, m_audioStream, m_audioFrame)) {
            return false;
        }
    }
    m_pending.remove(0, used);
    return true;
}

void VideoWriter::release()
{
    av_frame_free(&m_videoFrame);
    av_frame_free(&m_audioFrame);
    av_packet_free(&m_packet);
    avcodec_free_context(&m_video);
    avcodec_free_context(&m_audio);
    if (m_format) {
        avio_closep(&m_format->pb);
        avformat_free_context(m_format);
        m_format = nullptr;
    }
}
