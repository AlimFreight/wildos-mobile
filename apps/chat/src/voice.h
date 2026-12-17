#pragma once

// Records a voice message: the microphone through the broker, encoded as it
// arrives into Opus in an Ogg file, which is what every Telegram client
// plays as a voice message. Also keeps the loudness for the bubble's
// waveform.

#include <QFile>
#include <QObject>
#include <QVector>

struct OpusEncoder;
class QSocketNotifier;

class VoiceRecorder : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool recording READ recording NOTIFY changed)
    Q_PROPERTY(bool starting READ starting NOTIFY changed)
    Q_PROPERTY(qreal seconds READ seconds NOTIFY tick)
    Q_PROPERTY(qreal level READ level NOTIFY tick)
    // denied, switched-off, absent, failed, or empty
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit VoiceRecorder(QObject *parent = nullptr);
    ~VoiceRecorder() override;

    bool recording() const { return m_fd >= 0; }
    bool starting() const { return m_starting; }
    qreal seconds() const { return m_samples / 48000.0; }
    qreal level() const { return m_level; }
    QString error() const { return m_error; }

    Q_INVOKABLE void start(const QString &reason);
    // Finishes the file and emits finished(), or drops it.
    Q_INVOKABLE void stop(bool keep);

    // Encodes raw s16le 48 kHz mono into a voice file (tests, demo).
    static bool encodeFile(const QString &rawPath, const QString &oggPath, QString *waveform, int *seconds);

signals:
    void changed();
    void tick();
    void finished(const QString &path, int seconds, const QString &waveform);

private:
    bool open(const QString &path);
    void feed(const char *data, qint64 bytes);
    void encodeFrame();
    void flushPage(bool last);
    void finish();
    QString waveform() const;
    void readSome();

    OpusEncoder *m_enc = nullptr;
    QFile m_file;
    QVector<qint16> m_pcm;
    QByteArray m_partial;
    QByteArray m_pagePackets;
    QVector<int> m_pageSizes;
    quint32 m_serial = 0;
    quint32 m_pageNo = 0;
    qint64 m_granule = 0;
    int m_preSkip = 0;
    qint64 m_samples = 0;
    QVector<float> m_peaks;
    float m_framePeak = 0;
    qreal m_level = 0;
    int m_fd = -1;
    bool m_starting = false;
    QString m_error;
    QSocketNotifier *m_notifier = nullptr;
};
