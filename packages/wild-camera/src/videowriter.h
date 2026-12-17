// Records the libcamera viewfinder's frames, and the microphone, to an MP4:
// H.264 through libx264 and AAC through FFmpeg's own encoder, on a thread
// of its own. Qt's recorder did this before, but it runs x264 at its
// slowest everyday preset with no way to choose another, which took seven
// cores at 1080p on the Pixel 6; here it runs at veryfast, as phone
// encoders without hardware do.
//
// Frames come in as RGB from the camera's thread and are turned upright
// and converted to 4:2:0 in one pass on the writer's thread. A frame that
// arrives while two are still waiting is dropped, as the viewfinder drops
// them, so a slow phone records fewer frames rather than falling behind.
#pragma once

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

struct AVCodecContext;
struct AVFormatContext;
struct AVFrame;
struct AVPacket;
struct AVStream;

class VideoWriter : public QObject
{
    Q_OBJECT
public:
    explicit VideoWriter(QObject *parent = nullptr);
    ~VideoWriter() override;

    // size is the upright picture; frames are rotation degrees clockwise
    // away from it. audioRate and audioChannels are the microphone's
    // format (16-bit samples), or 0 for a video without sound.
    bool open(const QString &path, QSize size, int rotation, int fps, int bitRate, int audioRate, int audioChannels);
    // From any thread. us is the frame's time in the video.
    void addVideo(const QImage &rgb, qint64 us);
    // Interleaved 16-bit samples, in order, with the pauses left out.
    void addAudio(const QByteArray &pcm);
    // Finishes the file on the writer's thread; finished() follows.
    void close();
    bool busy() const;

signals:
    void finished(bool ok);

private:
    struct Item {
        QImage video;
        qint64 us = 0;
        QByteArray audio;
    };
    void run();
    bool encodeVideo(const QImage &rgb, qint64 us);
    bool encodeAudio(const QByteArray &pcm);
    bool flush(AVCodecContext *codec, AVStream *stream, AVFrame *frame);
    bool openAudio(int rate, int channels);
    void release();

    AVFormatContext *m_format = nullptr;
    AVCodecContext *m_video = nullptr;
    AVCodecContext *m_audio = nullptr;
    AVStream *m_videoStream = nullptr;
    AVStream *m_audioStream = nullptr;
    AVFrame *m_videoFrame = nullptr;
    AVFrame *m_audioFrame = nullptr;
    AVPacket *m_packet = nullptr;
    int m_rotation = 0;
    int m_audioChannels = 0;
    // Samples carried over until there are enough for an AAC frame.
    QByteArray m_pending;
    qint64 m_audioSamples = 0;
    qint64 m_lastPts = -1;
    bool m_ok = true;

    std::thread m_thread;
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<Item> m_queue;
    int m_videoQueued = 0;
    bool m_closing = false;
};
