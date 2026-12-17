// The phone's cameras through libcamera, for phones whose cameras Qt
// Multimedia cannot open: the Pixel 6's sensors give raw Bayer frames that
// only libcamera's software ISP turns into pictures, and Qt's FFmpeg
// backend skips such devices. Frames go to the viewfinder's QVideoSink,
// turned upright for the sensor's mounting. The viewfinder runs from the
// sensor's binned mode where it has one (a quarter of the pixels to turn
// into a picture, so the phone stays cool, and less grain); a photo
// switches to full size for a moment, starting from the exposure the
// viewfinder found, and is saved as a JPEG.
//
// Video is recorded from the same viewfinder frames: cropped to 16:9 and
// handed to a VideoWriter, which turns them upright and encodes H.264 with
// the microphone's AAC into an MP4.
//
// Cameras that give no picture yet are left out (the Pixel 6's main
// camera, Samsung GN1, whose frames are black).
#pragma once

#include <QAudioSource>
#include <QImage>
#include <QLoggingCategory>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QStringList>
#include <QVideoSink>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <map>
#include <memory>
#include <vector>

class VideoWriter;

namespace libcamera {
class Camera;
class CameraManager;
class ControlList;
class FrameBuffer;
class FrameBufferAllocator;
class Request;
class Stream;
}

class LibcameraSource : public QObject
{
    Q_OBJECT
    // How many cameras there are to use; 0 when libcamera finds none (a
    // PC, the emulator), and the page uses Qt Multimedia instead.
    Q_PROPERTY(int count READ count NOTIFY camerasChanged)
    // "back" or "front" for each camera, in order.
    Q_PROPERTY(QStringList locations READ locations NOTIFY camerasChanged)
    Q_PROPERTY(int index READ index WRITE setIndex NOTIFY indexChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(QString error READ error NOTIFY runningChanged)
    Q_PROPERTY(QVideoSink *videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)
    // The picture's size as shown (after turning upright), for the layout.
    Q_PROPERTY(QSize frameSize READ frameSize NOTIFY frameSizeChanged)
    // Exposure compensation in EV (-2 to 2), where the camera's ISP takes
    // it; canAdjustExposure says whether it does.
    Q_PROPERTY(qreal exposureValue READ exposureValue WRITE setExposureValue NOTIFY exposureValueChanged)
    // What the sensor is doing now, for the readout under the viewfinder:
    // the exposure time in microseconds and the gain as ISO (gain x 100).
    Q_PROPERTY(int exposureUs READ exposureUs NOTIFY meteringChanged)
    Q_PROPERTY(int iso READ iso NOTIFY meteringChanged)
    // Night mode: a photo may take frames up to a quarter of a second and
    // merges the longer burst.
    Q_PROPERTY(bool night READ night WRITE setNight NOTIFY nightChanged)
    // Pro mode: a fixed shutter (microseconds) and ISO; 0 leaves each to
    // the camera.
    Q_PROPERTY(int manualExposureUs READ manualExposureUs WRITE setManualExposureUs NOTIFY manualChanged)
    Q_PROPERTY(int manualIso READ manualIso WRITE setManualIso NOTIFY manualChanged)
    Q_PROPERTY(bool canAdjustExposure READ canAdjustExposure NOTIFY runningChanged)
    // Digital zoom, 1 to maxZoom: the viewfinder scales itself, photos and
    // video are cropped here.
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY zoomChanged)
    Q_PROPERTY(qreal maxZoom READ maxZoom CONSTANT)
    // Front camera photos saved as the viewfinder shows them (mirrored).
    Q_PROPERTY(bool mirrorFront READ mirrorFront WRITE setMirrorFront NOTIFY mirrorFrontChanged)
    // "off", "on" or "auto": the torch LED lit through a photo's burst, as
    // the phone has no flash the kernel drives (auto: when the light is low).
    Q_PROPERTY(QString flash READ flash WRITE setFlash NOTIFY flashChanged)
    Q_PROPERTY(bool hasFlash READ hasFlash CONSTANT)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY recordingChanged)
    Q_PROPERTY(qint64 recordedMs READ recordedMs NOTIFY recordedMsChanged)
public:
    explicit LibcameraSource(QObject *parent = nullptr);
    ~LibcameraSource() override;

    int count() const { return int(m_cameras.size()); }
    QStringList locations() const { return m_locations; }
    int index() const { return m_index; }
    void setIndex(int index);
    bool active() const { return m_active; }
    void setActive(bool active);
    bool running() const { return m_running; }
    QString error() const { return m_error; }
    QVideoSink *videoSink() const { return m_sink; }
    void setVideoSink(QVideoSink *sink);
    QSize frameSize() const { return m_frameSize; }
    qreal exposureValue() const { return m_ev; }
    int exposureUs() const { return m_exposure; }
    int iso() const { return qRound(m_gain * 100); }
    bool night() const { return m_night; }
    void setNight(bool on);
    int manualExposureUs() const { return m_manualExposure; }
    void setManualExposureUs(int us);
    int manualIso() const { return m_manualIso; }
    void setManualIso(int iso);
    void setExposureValue(qreal ev);
    bool canAdjustExposure() const { return m_hasEv; }
    qreal zoom() const { return m_zoom; }
    void setZoom(qreal zoom);
    qreal maxZoom() const { return 4; }
    bool mirrorFront() const { return m_mirrorFront; }
    void setMirrorFront(bool mirror);
    QString flash() const { return m_flash; }
    void setFlash(const QString &mode);
    bool hasFlash() const { return !m_torchPath.isEmpty(); }
    bool recording() const { return m_recording; }
    bool paused() const { return m_paused; }
    qint64 recordedMs() const;

    // Saves the next frame to path as a JPEG; saved() or failed() follows.
    // While recording it takes the next video frame, without the switch to
    // full size.
    Q_INVOKABLE void capture(const QString &path);
    // Records to path (MP4) at height lines (1080 or 720), upright, with
    // the microphone when audio is true; recordingSaved() or
    // recordingFailed() follows stopRecording().
    Q_INVOKABLE void startRecording(const QString &path, int height, bool audio);
    Q_INVOKABLE void stopRecording();
    // Looks again once the Camera switch has been turned on.
    void rescan();
    Q_INVOKABLE void setPaused(bool paused);

signals:
    void camerasChanged();
    void indexChanged();
    void activeChanged();
    void runningChanged();
    void videoSinkChanged();
    void frameSizeChanged();
    void saved(const QString &path);
    void failed(const QString &path);
    void exposureValueChanged();
    void meteringChanged();
    void nightChanged();
    void manualChanged();
    void zoomChanged();
    void mirrorFrontChanged();
    void flashChanged();
    void recordingChanged();
    void recordedMsChanged();
    void recordingSaved(const QString &path);
    void recordingFailed(const QString &path);

private:
    void enumerate();
    void start(bool still = false);
    void stop();
    void setTorch(bool on);
    void requestCompleted(libcamera::Request *request);
    void deliver(const QImage &image);
    void writePhoto(std::vector<QImage> frames, const QString &path, bool front);
    QImage videoFrame(const QImage &sensor) const;
    void record(const QImage &view, qint64 us);
    void writerFinished(bool ok);

    std::unique_ptr<libcamera::CameraManager> m_manager;
    std::vector<std::shared_ptr<libcamera::Camera>> m_cameras;
    QStringList m_locations;
    std::vector<int> m_rotations;
    std::shared_ptr<libcamera::Camera> m_camera;
    std::unique_ptr<libcamera::FrameBufferAllocator> m_allocator;
    std::vector<std::unique_ptr<libcamera::Request>> m_requests;
    libcamera::Stream *m_stream = nullptr;
    // Each buffer mapped once (fd and offset to address and length).
    std::map<const libcamera::FrameBuffer *, std::pair<uchar *, size_t>> m_maps;
    QSize m_size;
    int m_stride = 0;
    int m_rotation = 0;
    bool m_front = false;

    int m_index = 0;
    bool m_active = false;
    bool m_running = false;
    QString m_error;
    QPointer<QVideoSink> m_sink;
    QSize m_frameSize;

    // Written on libcamera's thread, read on ours.
    QMutex m_lock;
    QString m_capturePath;
    // Full-size frames still to let pass before the photo, while the
    // exposure settles after the switch; 0 while the burst is being
    // gathered; -1 when not taking one.
    std::atomic<int> m_stillWait = -1;
    bool m_still = false;
    // The photo's frames so far, on libcamera's thread only.
    std::vector<QImage> m_burst;
    QString m_burstPath;
    QString m_flash = QStringLiteral("off");
    QString m_torchPath;
    int m_torchMax = 0;
    std::atomic<bool> m_torchOn = false;
    // The exposure the last frame had, carried into the photo's start.
    std::atomic<int> m_exposure = 0;
    std::atomic<float> m_gain = 0;
    // The sensor's full size, to know whether a photo needs the switch.
    QSize m_fullSize;
    // Exposure and gain every 30 frames, for tuning
    // (QT_LOGGING_RULES=wild.camera.frames.info=true).
    QLoggingCategory m_frameLog{"wild.camera.frames", QtWarningMsg};
    int m_frames = 0;
    // The viewfinder takes at most one frame at a time; frames that arrive
    // while one is on its way are skipped, so the preview never queues up.
    std::atomic<bool> m_frameInFlight = false;

    std::atomic<float> m_ev = 0;
    std::atomic<bool> m_night = false;
    // The longest frame this stream allows, sent with every request: the
    // IPA lengthens frames in low light only as far as it (libcamera patch
    // 0013), so the viewfinder keeps 30 frames a second.
    std::atomic<int64_t> m_frameMaxUs = 0;
    std::atomic<int> m_manualExposure = 0;
    std::atomic<int> m_manualIso = 0;
    void setRequestControls(libcamera::ControlList &controls) const;
    bool m_hasEv = false;
    std::atomic<float> m_zoom = 1;
    std::atomic<bool> m_mirrorFront = false;

    // Recording: frames go from libcamera's thread straight to the writer,
    // which is swapped under m_lock.
    std::shared_ptr<VideoWriter> m_writer;
    QAudioSource *m_mic = nullptr;
    std::atomic<bool> m_recording = false;
    std::atomic<bool> m_paused = false;
    // Read on libcamera's thread for the video frames' size.
    std::atomic<int> m_videoHeight = 1080;
    // Sensor timestamps (us): of the first frame, and the time spent paused,
    // so the video runs on without the gaps.
    std::atomic<qint64> m_firstUs = -1;
    std::atomic<qint64> m_pausedUs = 0;
    std::atomic<qint64> m_lastUs = 0;
    std::atomic<bool> m_resumeGap = false;
    QString m_videoPath;
    bool m_stopping = false;
};
