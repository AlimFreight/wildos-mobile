#pragma once

// Takes a photo for a chat. Platform level 1 hands an app the camera as a
// V4L2 device through the broker (after the person allows it) and has no
// frame API yet, so this reads frames from that device itself: a live view
// into a QVideoSink and a JPEG of the frame on screen when the shutter is
// pressed.

#include <QImage>
#include <QObject>
#include <QPointer>
#include <QVideoSink>

class QSocketNotifier;

class Camera : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVideoSink *videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(bool starting READ starting NOTIFY changed)
    // denied, switched-off, absent, failed, or empty
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit Camera(QObject *parent = nullptr);
    ~Camera() override;

    QVideoSink *videoSink() const { return m_sink; }
    void setVideoSink(QVideoSink *sink);
    bool active() const { return m_fd >= 0; }
    bool starting() const { return m_starting; }
    QString error() const { return m_error; }

    Q_INVOKABLE void start(const QString &reason);
    Q_INVOKABLE void stop();
    // Saves the current frame and emits captured(path).
    Q_INVOKABLE void capture();

signals:
    void videoSinkChanged();
    void changed();
    void captured(const QString &path);

private:
    bool setup(int fd);
    void readFrame();
    QImage decode(const uchar *data, qsizetype size) const;

    QPointer<QVideoSink> m_sink;
    int m_fd = -1;
    bool m_starting = false;
    QString m_error;
    quint32 m_format = 0;
    int m_width = 0;
    int m_height = 0;
    int m_stride = 0;
    struct Buffer {
        void *start;
        size_t length;
    };
    QList<Buffer> m_buffers;
    QSocketNotifier *m_notifier = nullptr;
    QImage m_last;
};
