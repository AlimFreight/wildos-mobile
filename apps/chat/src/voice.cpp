#include "voice.h"

#include "broker.h"

#include <QDateTime>
#include <QDir>
#include <QJsonObject>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QtEndian>

#include <opus/opus.h>

#include <cmath>
#include <fcntl.h>
#include <unistd.h>

namespace {

constexpr int kRate = 48000;
constexpr int kFrame = 960; // 20 ms

quint32 oggCrc(const QByteArray &data)
{
    static quint32 table[256];
    static bool ready = false;
    if (!ready) {
        for (quint32 i = 0; i < 256; i++) {
            quint32 r = i << 24;
            for (int j = 0; j < 8; j++) r = (r & 0x80000000u) ? (r << 1) ^ 0x04c11db7u : r << 1;
            table[i] = r;
        }
        ready = true;
    }
    quint32 crc = 0;
    for (char c : data) crc = (crc << 8) ^ table[((crc >> 24) & 0xff) ^ uchar(c)];
    return crc;
}

void putLe32(QByteArray &b, quint32 v)
{
    char d[4];
    qToLittleEndian(v, d);
    b.append(d, 4);
}

void putLe16(QByteArray &b, quint16 v)
{
    char d[2];
    qToLittleEndian(v, d);
    b.append(d, 2);
}

}

VoiceRecorder::VoiceRecorder(QObject *parent)
    : QObject(parent)
{
}

VoiceRecorder::~VoiceRecorder()
{
    stop(false);
}

bool VoiceRecorder::open(const QString &path)
{
    int err = 0;
    m_enc = opus_encoder_create(kRate, 1, OPUS_APPLICATION_VOIP, &err);
    if (err != OPUS_OK) return false;
    // About what Telegram's own apps send: clear speech, small files.
    opus_encoder_ctl(m_enc, OPUS_SET_BITRATE(32000));
    opus_int32 lookahead = 0;
    opus_encoder_ctl(m_enc, OPUS_GET_LOOKAHEAD(&lookahead));
    m_preSkip = lookahead;
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    m_serial = quint32(QDateTime::currentMSecsSinceEpoch());
    m_pageNo = 0;
    m_granule = 0;
    m_samples = 0;
    m_pcm.clear();
    m_partial.clear();
    m_peaks.clear();
    m_framePeak = 0;

    QByteArray head("OpusHead");
    head.append(char(1)).append(char(1));
    putLe16(head, quint16(m_preSkip));
    putLe32(head, kRate);
    putLe16(head, 0);
    head.append(char(0));
    m_pagePackets = head;
    m_pageSizes = {int(head.size())};
    flushPage(false);

    QByteArray tags("OpusTags");
    const QByteArray vendor(opus_get_version_string());
    putLe32(tags, vendor.size());
    tags.append(vendor);
    putLe32(tags, 0);
    m_pagePackets = tags;
    m_pageSizes = {int(tags.size())};
    flushPage(false);
    return true;
}

// One Ogg page holding the packets gathered so far.
void VoiceRecorder::flushPage(bool last)
{
    QByteArray lacing;
    for (int size : std::as_const(m_pageSizes)) {
        while (size >= 255) {
            lacing.append(char(255));
            size -= 255;
        }
        lacing.append(char(size));
    }
    QByteArray page("OggS");
    page.append(char(0));
    page.append(char((m_pageNo == 0 ? 2 : 0) | (last ? 4 : 0)));
    const qint64 granule = m_pageNo < 2 ? 0 : m_granule;
    char g[8];
    qToLittleEndian(quint64(granule), g);
    page.append(g, 8);
    putLe32(page, m_serial);
    putLe32(page, m_pageNo++);
    putLe32(page, 0);
    page.append(char(lacing.size()));
    page.append(lacing);
    page.append(m_pagePackets);
    const quint32 crc = oggCrc(page);
    qToLittleEndian(crc, page.data() + 22);
    m_file.write(page);
    m_pagePackets.clear();
    m_pageSizes.clear();
}

void VoiceRecorder::encodeFrame()
{
    unsigned char out[1500];
    const int n = opus_encode(m_enc, m_pcm.constData(), kFrame, out, sizeof(out));
    m_pcm.remove(0, kFrame);
    if (n < 0) return;
    m_granule = m_preSkip + m_samples - m_pcm.size();
    m_pagePackets.append(reinterpret_cast<const char *>(out), n);
    m_pageSizes.append(n);
    // About a second of audio per page, well inside the 255 lacing values.
    if (m_pageSizes.size() >= 50) flushPage(false);
}

void VoiceRecorder::feed(const char *data, qint64 bytes)
{
    m_partial.append(data, bytes);
    const int whole = m_partial.size() / 2;
    for (int i = 0; i < whole; i++) {
        const qint16 s = qFromLittleEndian<qint16>(m_partial.constData() + 2 * i);
        m_pcm.append(s);
        m_framePeak = qMax(m_framePeak, std::abs(s) / 32768.0f);
        m_samples++;
        if (m_samples % kFrame == 0) {
            m_peaks.append(m_framePeak);
            m_level = m_framePeak;
            m_framePeak = 0;
        }
        if (m_pcm.size() >= kFrame) encodeFrame();
    }
    m_partial.remove(0, whole * 2);
}

void VoiceRecorder::finish()
{
    if (!m_pcm.isEmpty()) {
        const int pad = kFrame - int(m_pcm.size());
        m_pcm.resize(kFrame);
        m_samples += pad;
        encodeFrame();
        m_samples -= pad;
    }
    m_granule = m_preSkip + m_samples;
    flushPage(true);
    m_file.close();
    opus_encoder_destroy(m_enc);
    m_enc = nullptr;
}

// Telegram's waveform: 100 loudness values of 5 bits each, packed.
QString VoiceRecorder::waveform() const
{
    const int count = 100;
    QVector<int> values(count, 0);
    float top = 0.01f;
    for (float p : m_peaks) top = qMax(top, p);
    for (int i = 0; i < count && !m_peaks.isEmpty(); i++) {
        const int from = i * int(m_peaks.size()) / count;
        const int to = qMax(from + 1, (i + 1) * int(m_peaks.size()) / count);
        float peak = 0;
        for (int j = from; j < to && j < m_peaks.size(); j++) peak = qMax(peak, m_peaks.at(j));
        values[i] = qBound(0, int(std::lround(peak / top * 31)), 31);
    }
    QByteArray bytes((count * 5 + 7) / 8, 0);
    for (int i = 0; i < count; i++) {
        const int bit = i * 5;
        bytes[bit / 8] = char(uchar(bytes[bit / 8]) | ((values[i] << (bit % 8)) & 0xff));
        if (bit % 8 > 3) bytes[bit / 8 + 1] = char(uchar(bytes[bit / 8 + 1]) | (values[i] >> (8 - bit % 8)));
    }
    return QString::fromLatin1(bytes.toBase64());
}

void VoiceRecorder::start(const QString &reason)
{
    if (recording() || m_starting) return;
    m_error.clear();
    m_starting = true;
    emit changed();
    Broker::call(this, {{"op", "microphone"}, {"reason", reason}}, [this](const QJsonObject &r, int fd) {
        m_starting = false;
        if (!r.value("ok").toBool() || fd < 0) {
            if (fd >= 0) ::close(fd);
            m_error = r.value("error").toString("failed");
            emit changed();
            return;
        }
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/voice";
        QDir().mkpath(dir);
        if (!open(dir + "/" + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".ogg")) {
            ::close(fd);
            m_error = "failed";
            emit changed();
            return;
        }
        ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
        m_fd = fd;
        m_notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
        connect(m_notifier, &QSocketNotifier::activated, this, &VoiceRecorder::readSome);
        emit changed();
    });
}

void VoiceRecorder::readSome()
{
    char buf[9600];
    for (;;) {
        const ssize_t n = ::read(m_fd, buf, sizeof(buf));
        if (n > 0) {
            feed(buf, n);
            continue;
        }
        if (n == 0) {
            stop(true);
            return;
        }
        break;
    }
    emit tick();
}

void VoiceRecorder::stop(bool keep)
{
    if (m_fd < 0) return;
    delete m_notifier;
    m_notifier = nullptr;
    ::close(m_fd);
    m_fd = -1;
    const QString path = m_file.fileName();
    finish();
    const int secs = int(std::lround(seconds()));
    m_level = 0;
    emit changed();
    if (keep && secs >= 1) emit finished(path, secs, waveform());
    else QFile::remove(path);
}

bool VoiceRecorder::encodeFile(const QString &rawPath, const QString &oggPath, QString *wave, int *secs)
{
    QFile raw(rawPath);
    if (!raw.open(QIODevice::ReadOnly)) return false;
    VoiceRecorder r;
    if (!r.open(oggPath)) return false;
    const QByteArray all = raw.readAll();
    r.feed(all.constData(), all.size());
    *secs = int(std::lround(r.seconds()));
    r.finish();
    *wave = r.waveform();
    return true;
}
