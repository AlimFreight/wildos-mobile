#include "voicelevel.h"

#include <QDateTime>
#include <QtMath>

#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <spa/pod/builder.h>

#include <cmath>

namespace {
constexpr int kBars = 40;
// Below about -60 dBFS is silence; -10 dBFS fills the bars.
constexpr qreal kFloorDb = -60;
constexpr qreal kRangeDb = 50;
// About -42 dBFS: quiet speech on a phone line clears it, line hiss does not.
constexpr qreal kSpeechLevel = 0.36;
constexpr int kSpeechHoldMs = 500;
constexpr int kStaleMs = 400;
}

struct VoiceLevelHooks
{
    static void process(void *data)
    {
        auto *self = static_cast<VoiceLevel *>(data);
        pw_buffer *b = pw_stream_dequeue_buffer(self->m_stream);
        if (!b) {
            return;
        }
        const spa_data &d = b->buffer->datas[0];
        if (d.data && d.chunk) {
            const auto *samples = reinterpret_cast<const float *>(static_cast<const char *>(d.data) + d.chunk->offset);
            const uint32_t n = d.chunk->size / sizeof(float);
            double sum = 0;
            for (uint32_t i = 0; i < n; i++) {
                sum += double(samples[i]) * samples[i];
            }
            self->feed(n ? float(std::sqrt(sum / n)) : 0.f);
        }
        pw_stream_queue_buffer(self->m_stream, b);
    }
};

static const pw_stream_events kEvents = [] {
    pw_stream_events e{};
    e.version = PW_VERSION_STREAM_EVENTS;
    e.process = &VoiceLevelHooks::process;
    return e;
}();

VoiceLevel::VoiceLevel(bool demo, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
{
    for (int i = 0; i < kBars; i++) {
        m_history.append(0);
    }
    m_tick.setInterval(33);
    connect(&m_tick, &QTimer::timeout, this, &VoiceLevel::tick);
}

VoiceLevel::~VoiceLevel()
{
    stop();
}

void VoiceLevel::setActive(bool on)
{
    if (on == m_active) {
        return;
    }
    m_active = on;
    if (on) {
        start();
    } else {
        stop();
    }
    emit activeChanged();
}

void VoiceLevel::feed(float rms)
{
    m_rms.store(rms, std::memory_order_relaxed);
    m_lastBuffer.store(QDateTime::currentMSecsSinceEpoch(), std::memory_order_relaxed);
}

void VoiceLevel::start()
{
    m_demoClock.start();
    m_tick.start();
    pw_init(nullptr, nullptr);
    m_loop = pw_thread_loop_new("wild-phone-level", nullptr);
    if (!m_loop) {
        return;
    }
    // Capture the default output's monitor. Passive, so it never keeps the
    // output running on its own: with nothing playing there is no level.
    pw_properties *props = pw_properties_new(
        PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Communication",
        PW_KEY_STREAM_CAPTURE_SINK, "true", PW_KEY_NODE_PASSIVE, "true",
        PW_KEY_NODE_NAME, "wild-phone-voice-level", PW_KEY_APP_NAME, "Phone", nullptr);
    pw_thread_loop_lock(m_loop);
    m_stream = pw_stream_new_simple(pw_thread_loop_get_loop(m_loop), "Call loudness", props, &kEvents, this);
    if (m_stream) {
        uint8_t buffer[1024];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
        spa_audio_info_raw info{};
        info.format = SPA_AUDIO_FORMAT_F32;
        info.rate = 16000;
        info.channels = 1;
        const spa_pod *params[1] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
        pw_stream_connect(m_stream, PW_DIRECTION_INPUT, PW_ID_ANY,
                          pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS),
                          params, 1);
    }
    pw_thread_loop_unlock(m_loop);
    pw_thread_loop_start(m_loop);
}

void VoiceLevel::stop()
{
    m_tick.stop();
    if (m_loop) {
        pw_thread_loop_stop(m_loop);
        if (m_stream) {
            pw_stream_destroy(m_stream);
            m_stream = nullptr;
        }
        pw_thread_loop_destroy(m_loop);
        m_loop = nullptr;
    }
    m_lastBuffer.store(0);
    m_rms.store(0);
    m_available = m_speaking = false;
    for (qreal &v : m_history) {
        v = 0;
    }
    emit levelChanged();
}

void VoiceLevel::tick()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool live = now - m_lastBuffer.load(std::memory_order_relaxed) < kStaleMs;
    qreal level = 0;
    bool available = live;
    if (live) {
        const float rms = m_rms.load(std::memory_order_relaxed);
        const qreal db = rms > 0 ? 20 * std::log10(rms) : -120;
        level = qBound<qreal>(0, (db - kFloorDb) / kRangeDb, 1);
    } else if (m_demo) {
        // Demo mode only, for screenshots: a voice-like rise and fall.
        const qreal t = m_demoClock.elapsed() / 1000.0;
        const qreal phrase = 0.5 + 0.5 * std::sin(t * 1.7);
        level = qBound<qreal>(0, 0.45 + 0.55 * phrase * (0.7 + 0.3 * std::sin(t * 11.0) * std::sin(t * 4.3)), 1);
        available = true;
    }
    // Rise at once, fall back gently, as a level meter does.
    const qreal previous = m_history.isEmpty() ? 0 : m_history.first();
    const qreal smoothed = level > previous ? level : previous * 0.82 + level * 0.18;
    m_history.prepend(smoothed);
    while (m_history.size() > kBars) {
        m_history.removeLast();
    }
    if (smoothed > kSpeechLevel) {
        m_lastSpeech.start();
    }
    m_available = available;
    m_speaking = available && m_lastSpeech.isValid() && m_lastSpeech.elapsed() < kSpeechHoldMs;
    emit levelChanged();
}
