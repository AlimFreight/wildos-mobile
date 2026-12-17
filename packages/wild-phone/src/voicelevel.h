// How loud the other person is, for the call screen's waveform. Reads the
// level of what the phone is playing (the default output's monitor) through
// PipeWire while a call is on screen. Only a loudness number is kept; no
// sound is stored or sent anywhere.
//
// On phones whose call audio goes from the modem to the speaker in hardware
// nothing passes through PipeWire, so available stays false and the screen
// shows flat bars instead of guessing.
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <atomic>

struct pw_thread_loop;
struct pw_stream;

class VoiceLevel : public QObject
{
    Q_OBJECT
    friend struct VoiceLevelHooks;
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool available READ available NOTIFY levelChanged)
    Q_PROPERTY(bool speaking READ speaking NOTIFY levelChanged)
    // Recent loudness, newest first, each 0 to 1 (40 values, ~30 a second).
    Q_PROPERTY(QList<qreal> history READ history NOTIFY levelChanged)
public:
    explicit VoiceLevel(bool demo, QObject *parent = nullptr);
    ~VoiceLevel() override;

    bool active() const { return m_active; }
    void setActive(bool on);
    bool available() const { return m_available; }
    bool speaking() const { return m_speaking; }
    QList<qreal> history() const { return m_history; }

    // Called on PipeWire's thread with each buffer's RMS.
    void feed(float rms);

signals:
    void activeChanged();
    void levelChanged();

private:
    void start();
    void stop();
    void tick();

    bool m_demo = false;
    bool m_active = false;
    bool m_available = false;
    bool m_speaking = false;
    QList<qreal> m_history;
    QTimer m_tick;
    QElapsedTimer m_demoClock;
    QElapsedTimer m_lastSpeech;

    std::atomic<float> m_rms{0};
    std::atomic<qint64> m_lastBuffer{0};
    pw_thread_loop *m_loop = nullptr;
    pw_stream *m_stream = nullptr;
};
