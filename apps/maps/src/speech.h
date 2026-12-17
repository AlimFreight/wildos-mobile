#pragma once

// Spoken directions, made on the phone by eSpeak NG (bundled, GPL-3.0) and
// played through the sound server with the `audio` permission. Nothing
// leaves the phone. Sentences are made on a thread of their own so a long
// one never holds up the map, and queued so two never talk over each other.

#include <QAudioSink>
#include <QBuffer>
#include <QObject>
#include <QStringList>
#include <QThread>

#include <memory>

class Synthesizer;

class Speech : public QObject
{
    Q_OBJECT
public:
    Speech();
    ~Speech() override;
    bool available() const { return m_rate > 0; }
    void say(const QString &text);
    void stop();

signals:
    void synthesize(const QString &text);

private:
    void play(const QByteArray &pcm);
    void playNext();

    int m_rate = 0;
    QThread m_thread;
    Synthesizer *m_synth = nullptr;
    std::unique_ptr<QAudioSink> m_sink;
    QBuffer m_buffer;
    QList<QByteArray> m_queue;
};
