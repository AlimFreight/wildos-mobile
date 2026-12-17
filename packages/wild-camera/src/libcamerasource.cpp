// libcamera first: Qt's "signals" and "emit" macros break its headers.
#include <libcamera/libcamera.h>
#include <sys/mman.h>

#include "libcamerasource.h"

#include <ctime>
#include "camerabackend.h"
#include "videowriter.h"
#include "photoprocess.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>

#include <QImageWriter>
#include <QVideoFrame>
#include <QMetaObject>
#include <QUrl>
#include <QTransform>
#include <QAudioSource>
#include <QMediaDevices>
#include <QThreadPool>

using namespace libcamera;

// Cameras with no picture yet, by sensor model.
static const QStringList kHidden = {QStringLiteral("s5kgn1")};
// The viewfinder needs no more than about the screen's height: a
// smaller copy uploads faster and leaves the full frame for photos.
static const int kPreviewLong = 2000;
// A sensor bigger than this has a binned mode the viewfinder uses.
static const int kBinAbove = 2000;
// Full-size frames let pass before the photo, for the exposure to settle.
static const int kStillSettle = 4;
// Frames merged into a photo: noise falls with the square root of the
// count, and six take a fifth of a second at 30 fps. In dim light, where
// the sensor is at high gain, ten: a third of a second.
static const int kBurst = 6;
static const int kBurstDim = 10;
static const float kDimGain = 8.f;
// Frames for the exposure to settle on the torch's light once it is lit.
static const int kFlashSettle = 8;
// The viewfinder and video stay at 30 frames a second, as on Android; a
// dim preview dropped to 15 and felt laggy. A photo's frames may run to
// 1/15 s in dim light before the gain rises, which is what makes the grain.
static const int64_t kFrameMinUs = 33333;
static const int64_t kFrameMaxPreviewUs = 33333;
static const int64_t kFrameMaxUs = 66666;
// Night mode lets a photo's frames run this long.
static const int64_t kFrameMaxNightUs = 250000;
static const int kVideoRate = 30;

LibcameraSource::LibcameraSource(QObject *parent)
    : QObject(parent)
{
    enumerate();
    // The torch LED, which stands in for a flash: the rear LED's class
    // device, writable by the feedbackd group the phone's user is in.
    const QDir leds(QStringLiteral("/sys/class/leds"));
    for (const QString &led : leds.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (led.contains(QLatin1String("torch")) || led.contains(QLatin1String("flash"))) {
            QFile max(leds.filePath(led + QStringLiteral("/max_brightness")));
            if (max.open(QIODevice::ReadOnly)) {
                m_torchMax = max.readAll().trimmed().toInt();
                m_torchPath = leds.filePath(led + QStringLiteral("/brightness"));
            }
            break;
        }
    }
}

// The cameras libcamera can open now. With the Camera switch off their nodes
// are root's (wild-privacy-guard), so there are none until it goes on.
void LibcameraSource::enumerate()
{
    // The software ISP's GPU path, libcamera's default: a third of the CPU
    // the CPU path takes. Its exposure loop used to stall on the Pixel 6,
    // which came from the sensor's too-short frames (libcamera patch 0010).
    m_manager = std::make_unique<CameraManager>();
    if (m_manager->start() != 0) {
        m_manager.reset();
        return;
    }
    // Back cameras first, as the page expects.
    for (const bool wantFront : {false, true}) {
        for (const std::shared_ptr<Camera> &camera : m_manager->cameras()) {
            const ControlList &props = camera->properties();
            const auto modelView = props.get(properties::Model).value_or(std::string_view());
            const QString model = QString::fromUtf8(modelView.data(), qsizetype(modelView.size()));
            const bool front = props.get(properties::Location).value_or(properties::CameraLocationBack)
                == properties::CameraLocationFront;
            if (front != wantFront || kHidden.contains(model, Qt::CaseInsensitive)) {
                continue;
            }
            m_cameras.push_back(camera);
            m_locations.append(front ? QStringLiteral("front") : QStringLiteral("back"));
            // libcamera gives the sensor's mounting counterclockwise; what
            // turns the picture upright is the same angle clockwise the
            // other way (Qt and QTransform turn clockwise). Taken as it
            // came, every picture was upside down.
            const int mounted = props.get(properties::Rotation).value_or(0);
            m_rotations.push_back((360 - mounted) % 360);
        }
    }
}

void LibcameraSource::rescan()
{
    if (!m_cameras.empty() || m_camera) {
        return;
    }
    m_locations.clear();
    m_rotations.clear();
    m_manager.reset();
    enumerate();
    if (!m_cameras.empty()) {
        emit camerasChanged();
    }
}

void LibcameraSource::setFlash(const QString &mode)
{
    if (mode == m_flash) {
        return;
    }
    m_flash = mode;
    emit flashChanged();
}

// Called on either thread; a write to the LED's file is all it does.
void LibcameraSource::setTorch(bool on)
{
    if (m_torchPath.isEmpty() || m_torchOn.exchange(on) == on) {
        return;
    }
    QFile led(m_torchPath);
    if (led.open(QIODevice::WriteOnly)) {
        led.write(QByteArray::number(on ? m_torchMax : 0));
    }
}

LibcameraSource::~LibcameraSource()
{
    stop();
    m_cameras.clear();
    if (m_manager) {
        m_manager->stop();
    }
}

void LibcameraSource::setIndex(int index)
{
    index = qBound(0, index, qMax(0, count() - 1));
    if (index == m_index) {
        return;
    }
    m_index = index;
    emit indexChanged();
    if (m_active) {
        stop();
        start();
    }
}

void LibcameraSource::setActive(bool active)
{
    if (active == m_active) {
        return;
    }
    m_active = active;
    emit activeChanged();
    if (active) {
        start();
    } else {
        stop();
    }
}

void LibcameraSource::setVideoSink(QVideoSink *sink)
{
    if (sink == m_sink) {
        return;
    }
    m_sink = sink;
    emit videoSinkChanged();
}

void LibcameraSource::start(bool still)
{
    if (m_camera || m_cameras.empty()) {
        return;
    }
    auto fail = [this](const QString &why) {
        qWarning("wild-camera: %s", qPrintable(why));
        m_error = why;
        stop();
        emit runningChanged();
    };

    m_camera = m_cameras[size_t(m_index)];
    m_rotation = m_rotations[size_t(m_index)];
    m_front = m_locations.value(m_index) == QLatin1String("front");
    if (m_camera->acquire() != 0) {
        m_camera.reset();
        fail(QStringLiteral("camera busy"));
        return;
    }
    std::unique_ptr<CameraConfiguration> config = m_camera->generateConfiguration({StreamRole::Viewfinder});
    if (!config || config->empty()) {
        fail(QStringLiteral("no configuration"));
        return;
    }
    StreamConfiguration &sc = config->at(0);
    sc.pixelFormat = formats::XRGB8888;
    // The whole sensor for a photo; for the viewfinder half each way where
    // the sensor is big enough to have a binned mode there.
    const SizeRange range = sc.formats().range(formats::XRGB8888);
    if (!range.max.isNull()) {
        sc.size = range.max;
        m_fullSize = QSize(int(range.max.width), int(range.max.height));
        if (!still && std::max(range.max.width, range.max.height) > unsigned(kBinAbove)) {
            sc.size = Size(range.max.width / 4 * 2, range.max.height / 4 * 2);
        }
    }
    sc.bufferCount = 4;
    if (config->validate() == CameraConfiguration::Invalid || m_camera->configure(config.get()) != 0) {
        fail(QStringLiteral("configure failed"));
        return;
    }
    m_stream = sc.stream();
    m_size = QSize(int(sc.size.width), int(sc.size.height));
    m_stride = int(sc.stride);

    m_allocator = std::make_unique<FrameBufferAllocator>(m_camera);
    if (m_allocator->allocate(m_stream) < 0) {
        fail(QStringLiteral("no buffers"));
        return;
    }
    for (const std::unique_ptr<FrameBuffer> &buffer : m_allocator->buffers(m_stream)) {
        const FrameBuffer::Plane &plane = buffer->planes()[0];
        const size_t length = plane.offset + plane.length;
        void *map = mmap(nullptr, length, PROT_READ, MAP_SHARED, plane.fd.get(), 0);
        if (map == MAP_FAILED) {
            fail(QStringLiteral("cannot map a buffer"));
            return;
        }
        m_maps[buffer.get()] = {static_cast<uchar *>(map) + plane.offset, length};
        std::unique_ptr<Request> request = m_camera->createRequest();
        if (!request || request->addBuffer(m_stream, buffer.get()) != 0) {
            fail(QStringLiteral("cannot make a request"));
            return;
        }
        m_requests.push_back(std::move(request));
    }

    m_camera->requestCompleted.connect(this, &LibcameraSource::requestCompleted);
    ControlList startControls(m_camera->controls());
    const ControlInfoMap &info = m_camera->controls();
    if (info.count(&controls::FrameDurationLimits)) {
        const int64_t limits[2] = {kFrameMinUs, !still ? kFrameMaxPreviewUs : m_night ? kFrameMaxNightUs : kFrameMaxUs};
        m_frameMaxUs = limits[1];
        startControls.set(controls::FrameDurationLimits, Span<const int64_t, 2>(limits));
    }
    if (still && m_exposure > 0 && info.count(&controls::ExposureTime) && info.count(&controls::AnalogueGain)) {
        startControls.set(controls::ExposureTime, int32_t(m_exposure));
        startControls.set(controls::AnalogueGain, float(m_gain));
    }
    m_still = still;
    if (m_camera->start(&startControls) != 0) {
        fail(QStringLiteral("start failed"));
        return;
    }
    m_hasEv = info.count(&controls::ExposureValue) > 0;
    for (const std::unique_ptr<Request> &request : m_requests) {
        setRequestControls(request->controls());
        m_camera->queueRequest(request.get());
    }

    const QSize shown = m_rotation % 180 ? m_size.transposed() : m_size;
    if (shown != m_frameSize) {
        m_frameSize = shown;
        emit frameSizeChanged();
    }
    m_error.clear();
    m_running = true;
    emit runningChanged();
}

void LibcameraSource::stop()
{
    // A photo's switch to full size never happens while recording, so a
    // stop here is the camera going away: the video ends with it.
    stopRecording();
    if (m_camera) {
        m_camera->stop();
        m_camera->requestCompleted.disconnect(this);
    }
    m_requests.clear();
    for (const auto &[buffer, map] : m_maps) {
        const FrameBuffer::Plane &plane = buffer->planes()[0];
        munmap(map.first - plane.offset, map.second);
    }
    m_maps.clear();
    if (m_allocator && m_stream) {
        m_allocator->free(m_stream);
    }
    m_allocator.reset();
    m_stream = nullptr;
    if (m_camera) {
        m_camera->release();
        m_camera.reset();
    }
    m_frameInFlight = false;
    m_stillWait = -1;
    m_burst.clear();
    setTorch(false);
    if (m_running) {
        m_running = false;
        emit runningChanged();
    }
}

// On libcamera's thread.
void LibcameraSource::requestCompleted(Request *request)
{
    if (request->status() == Request::RequestCancelled) {
        return;
    }
    FrameBuffer *buffer = request->buffers().begin()->second;
    const auto map = m_maps.find(buffer);
    if (map != m_maps.end() && buffer->metadata().status == FrameMetadata::FrameSuccess) {
        const QImage view(map->second.first, m_size.width(), m_size.height(), m_stride, QImage::Format_RGB32);
        const ControlList &meta = request->metadata();
        if (const auto exposure = meta.get(controls::ExposureTime)) {
            m_exposure = *exposure;
        }
        if (const auto gain = meta.get(controls::AnalogueGain)) {
            m_gain = *gain;
        }
        // The readout a few times a second, not every frame.
        if (m_frames % 8 == 0) {
            QMetaObject::invokeMethod(this, &LibcameraSource::meteringChanged, Qt::QueuedConnection);
        }
        if (m_frameLog.isInfoEnabled() && (++m_frames % 30 == 0 || m_stillWait > 0)) {
            const auto gains = meta.get(controls::ColourGains);
            qCInfo(m_frameLog, "%dx%d exposure %d us gain %.2f colour R %.2f B %.2f", m_size.width(), m_size.height(),
                   int(m_exposure), double(m_gain), gains ? double((*gains)[0]) : 0.0, gains ? double((*gains)[1]) : 0.0);
        }

        // A photo: once the exposure has had a few frames after a switch to
        // full size, a burst of frames to merge, then back to the
        // viewfinder. While recording, the next frame as it is.
        std::vector<QImage> photo;
        QString photoPath;
        bool backToViewfinder = false;
        if (m_stillWait > 0) {
            --m_stillWait;
        } else if (m_stillWait == 0) {
            if (m_burst.empty()) {
                QMutexLocker locker(&m_lock);
                m_burstPath.swap(m_capturePath);
            }
            m_burst.push_back(view.copy());
            if (m_frameLog.isInfoEnabled()) {
                const auto gains = meta.get(controls::ColourGains);
                qCInfo(m_frameLog, "burst %d: exposure %d us gain %.2f colour R %.2f B %.2f", int(m_burst.size()),
                       int(m_exposure), double(m_gain), gains ? double((*gains)[0]) : 0.0, gains ? double((*gains)[1]) : 0.0);
            }
            if (int(m_burst.size()) >= (m_gain >= kDimGain || m_night ? kBurstDim : kBurst)) {
                m_stillWait = -1;
                setTorch(false);
                photo.swap(m_burst);
                photoPath.swap(m_burstPath);
                backToViewfinder = m_still;
            }
        } else if (m_recording) {
            QMutexLocker locker(&m_lock);
            if (!m_capturePath.isEmpty()) {
                photoPath.swap(m_capturePath);
                photo.push_back(view.copy());
            }
        }
        if (backToViewfinder) {
            QMetaObject::invokeMethod(this, [this] {
                if (m_active) {
                    stop();
                    start(false);
                }
            }, Qt::QueuedConnection);
        }
        if (!photoPath.isEmpty()) {
            const bool front = m_front;
            QThreadPool::globalInstance()->start([this, photo = std::move(photo), photoPath, front]() mutable {
                writePhoto(std::move(photo), photoPath, front);
            });
        }
        if (m_recording && !m_paused) {
            record(view, qint64(buffer->metadata().timestamp / 1000));
        }
        if (!m_frameInFlight.exchange(true)) {
            QElapsedTimer copyTimer;
            copyTimer.start();
            const int longSide = qMax(m_size.width(), m_size.height());
            QImage preview = longSide > kPreviewLong
                ? view.scaled(m_size * kPreviewLong / longSide, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                : view.copy();
            if (m_frameLog.isInfoEnabled() && m_frames % 30 == 0) {
                qCInfo(m_frameLog, "preview copy %lld ms", qint64(copyTimer.elapsed()));
            }
            const qint64 sensorNs = qint64(buffer->metadata().timestamp);
            QMetaObject::invokeMethod(this, [this, preview, sensorNs] {
                deliver(preview);
                // How old the frame is when the viewfinder gets it, for tuning.
                if (m_frameLog.isInfoEnabled() && m_frames % 30 == 0) {
                    timespec now;
                    clock_gettime(CLOCK_BOOTTIME, &now);
                    const qint64 age = (qint64(now.tv_sec) * 1000000000 + now.tv_nsec - sensorNs) / 1000000;
                    qCInfo(m_frameLog, "frame age at the viewfinder %lld ms", age);
                }
            }, Qt::QueuedConnection);
        }
    }
    request->reuse(Request::ReuseBuffers);
    if (m_camera) {
        setRequestControls(request->controls());
        m_camera->queueRequest(request);
    }
}

void LibcameraSource::deliver(const QImage &image)
{
    m_frameInFlight = false;
    if (!m_sink || !m_running) {
        return;
    }
    QVideoFrame frame(image);
    frame.setRotation(QtVideo::Rotation(m_rotation));
    // The front camera shows as a mirror, as every phone does; the saved
    // photo is the right way round.
    frame.setMirrored(m_front);
    m_sink->setVideoFrame(frame);
}

void LibcameraSource::capture(const QString &path)
{
    if (!m_running || m_stillWait >= 0) {
        emit failed(path);
        return;
    }
    {
        QMutexLocker locker(&m_lock);
        m_capturePath = path;
    }
    // While recording, a snapshot is the next video frame as it is.
    if (m_recording) {
        return;
    }
    // The torch for Flash on, or for Flash auto in low light; the exposure
    // then needs a few frames to come down to its light.
    const bool flash = m_flash == QLatin1String("on") || (m_flash == QLatin1String("auto") && m_gain >= kDimGain);
    // A viewfinder running binned switches to full size for the photo;
    // one already at full size (the ultra-wide) gathers from the next frame.
    if (!m_still && m_size != m_fullSize) {
        stop();
        if (flash) {
            setTorch(true);
        }
        m_stillWait = flash ? kFlashSettle : kStillSettle;
        start(true);
    } else {
        if (flash) {
            setTorch(true);
        }
        m_stillWait = flash ? kFlashSettle : 0;
    }
}

// On a worker thread: the burst merged and finished, turned upright as the
// viewfinder shows it, cropped to the zoom, then saved.
void LibcameraSource::writePhoto(std::vector<QImage> frames, const QString &path, bool front)
{
    // For tuning the finish on a PC from the very frames the phone saw.
    const QString dump = qEnvironmentVariable("WILD_CAMERA_DUMP_BURST");
    if (!dump.isEmpty()) {
        QDir().mkpath(dump);
        const QString stem = QFileInfo(path).completeBaseName();
        for (size_t i = 0; i < frames.size(); ++i) {
            frames[i].save(QStringLiteral("%1/%2_%3.png").arg(dump, stem).arg(i), "png", 10);
        }
    }
    QImage image = PhotoProcess::finish(frames);
    frames.clear();
    if (m_rotation) {
        image = image.transformed(QTransform().rotate(m_rotation));
    }
    const qreal zoom = m_zoom;
    if (zoom > 1.01) {
        const QSize size = (QSizeF(image.size()) / zoom).toSize();
        image = image.copy(QRect(QPoint((image.width() - size.width()) / 2, (image.height() - size.height()) / 2), size));
    }
    if (front && m_mirrorFront) {
        image = image.mirrored(true, false);
    }
    QImageWriter writer(path, "jpeg");
    writer.setQuality(92);
    const bool ok = writer.write(image);
    QMetaObject::invokeMethod(this, [this, ok, path] {
        if (ok) {
            emit saved(path);
        } else {
            emit failed(path);
        }
    }, Qt::QueuedConnection);
}

// Every request carries the exposure compensation, and in Pro mode the
// fixed shutter and gain (libcamera's manual modes, where the camera has
// them).
void LibcameraSource::setRequestControls(ControlList &list) const
{
    const ControlInfoMap &info = m_camera->controls();
    if (m_hasEv) {
        list.set(controls::ExposureValue, float(m_ev));
    }
    if (m_frameMaxUs > 0 && info.count(&controls::FrameDurationLimits)) {
        const int64_t limits[2] = {kFrameMinUs, m_frameMaxUs};
        list.set(controls::FrameDurationLimits, Span<const int64_t, 2>(limits));
    }
    const int exposure = m_manualExposure;
    const int iso = m_manualIso;
    if (info.count(&controls::ExposureTimeMode)) {
        list.set(controls::ExposureTimeMode, exposure > 0 ? controls::ExposureTimeModeManual : controls::ExposureTimeModeAuto);
    }
    if (exposure > 0 && info.count(&controls::ExposureTime)) {
        list.set(controls::ExposureTime, int32_t(exposure));
    }
    if (info.count(&controls::AnalogueGainMode)) {
        list.set(controls::AnalogueGainMode, iso > 0 ? controls::AnalogueGainModeManual : controls::AnalogueGainModeAuto);
    }
    if (iso > 0 && info.count(&controls::AnalogueGain)) {
        list.set(controls::AnalogueGain, float(iso / 100.0));
    }
}

void LibcameraSource::setNight(bool on)
{
    if (on == m_night) {
        return;
    }
    m_night = on;
    emit nightChanged();
}

void LibcameraSource::setManualExposureUs(int us)
{
    us = qMax(0, us);
    if (us == m_manualExposure) {
        return;
    }
    m_manualExposure = us;
    emit manualChanged();
}

void LibcameraSource::setManualIso(int iso)
{
    iso = qMax(0, iso);
    if (iso == m_manualIso) {
        return;
    }
    m_manualIso = iso;
    emit manualChanged();
}

void LibcameraSource::setExposureValue(qreal ev)
{
    ev = qBound(-2.0, ev, 2.0);
    if (qAbs(ev - m_ev) < 0.01) {
        return;
    }
    m_ev = float(ev);
    emit exposureValueChanged();
}

void LibcameraSource::setZoom(qreal zoom)
{
    zoom = qBound(1.0, zoom, maxZoom());
    if (qAbs(zoom - m_zoom) < 0.001) {
        return;
    }
    m_zoom = float(zoom);
    emit zoomChanged();
}

void LibcameraSource::setMirrorFront(bool mirror)
{
    if (mirror == m_mirrorFront) {
        return;
    }
    m_mirrorFront = mirror;
    emit mirrorFrontChanged();
}

// On libcamera's thread: the middle 16:9 of the frame, less the zoom, at
// the recording's size, copied out of the buffer the camera reuses. It is
// turned upright as it is converted.
QImage LibcameraSource::videoFrame(const QImage &sensor) const
{
    const int lines = m_videoHeight;
    const QSize target(lines * 16 / 9, lines);
    QSizeF crop(sensor.width(), sensor.width() * 9.0 / 16);
    if (crop.height() > sensor.height()) {
        crop = QSizeF(sensor.height() * 16.0 / 9, sensor.height());
    }
    crop /= qreal(m_zoom);
    // Where the frame has the pixels already, a straight crop with no
    // scaling: 1080p from the 2016 wide binned ultra-wide.
    if (crop.width() >= target.width() && crop.height() >= target.height() && m_zoom < 1.01f) {
        crop = target;
    }
    const QSize c = crop.toSize();
    const QPoint at(((sensor.width() - c.width()) / 2) & ~1, ((sensor.height() - c.height()) / 2) & ~1);
    QImage frame = sensor.copy(QRect(at, c));
    if (frame.size() != target) {
        frame = frame.scaled(target, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    }
    return frame;
}

// On libcamera's thread: the frame's time in the video, sensor time less
// the time spent paused, then on to the writer. Frames that come while the
// writer still has two waiting are dropped, as the viewfinder's are.
void LibcameraSource::record(const QImage &view, qint64 us)
{
    std::shared_ptr<VideoWriter> writer;
    {
        QMutexLocker locker(&m_lock);
        writer = m_writer;
    }
    if (!writer || writer->busy()) {
        return;
    }
    const bool first = m_firstUs < 0;
    if (first) {
        m_firstUs = us;
    }
    // The first frame after a pause follows straight on from the last one
    // before it.
    if (m_resumeGap.exchange(false)) {
        m_pausedUs = us - m_firstUs - m_lastUs - 1000000 / kVideoRate;
    }
    const qint64 at = us - m_firstUs - m_pausedUs;
    const qint64 before = m_lastUs;
    if (at < before) {
        return;
    }
    m_lastUs = at;
    const QImage frame = videoFrame(view);
    writer->addVideo(frame, at);
    // The first frame, small, for the last-capture thumbnail.
    if (first) {
        const QString poster = CameraBackend::posterPath(m_videoPath);
        const int rotation = m_rotation;
        QThreadPool::globalInstance()->start([frame, poster, rotation] {
            QImage small = frame.scaled(QSize(320, 320), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            if (rotation) {
                small = small.transformed(QTransform().rotate(rotation));
            }
            QDir().mkpath(QFileInfo(poster).absolutePath());
            small.save(poster, "jpeg", 85);
        });
    }
    if (at / 250000 != before / 250000) {
        QMetaObject::invokeMethod(this, &LibcameraSource::recordedMsChanged, Qt::QueuedConnection);
    }
}

qint64 LibcameraSource::recordedMs() const
{
    return m_lastUs / 1000;
}

void LibcameraSource::startRecording(const QString &path, int height, bool audio)
{
    bool busy;
    {
        QMutexLocker locker(&m_lock);
        busy = !m_running || m_recording || m_writer;
    }
    if (busy) {
        emit recordingFailed(path);
        return;
    }
    m_videoHeight = height >= 1080 ? 1080 : 720;
    const int lines = m_videoHeight;
    const QSize landscape(lines * 16 / 9, lines);
    const QSize upright = m_rotation % 180 ? landscape.transposed() : landscape;

    // The microphone as 16-bit samples, at its own rate where it takes
    // them, else 48 kHz mono; a phone without one (the Pixel 6 so far)
    // records without sound.
    QAudioFormat format;
    const QAudioDevice mic = audio ? QMediaDevices::defaultAudioInput() : QAudioDevice();
    if (!mic.isNull()) {
        format = mic.preferredFormat();
        format.setSampleFormat(QAudioFormat::Int16);
        format.setChannelCount(qBound(1, format.channelCount(), 2));
        if (!mic.isFormatSupported(format)) {
            format = QAudioFormat();
            format.setSampleRate(48000);
            format.setChannelCount(1);
            format.setSampleFormat(QAudioFormat::Int16);
            if (!mic.isFormatSupported(format)) {
                format = QAudioFormat();
            }
        }
    }

    auto writer = std::make_shared<VideoWriter>();
    // About what the OnePlus 6T writes: 17 Mb/s at 1080p, 10 at 720p.
    if (!writer->open(path, upright, m_rotation, kVideoRate, lines >= 1080 ? 17000000 : 10000000,
                      format.isValid() ? format.sampleRate() : 0, format.isValid() ? format.channelCount() : 0)) {
        emit recordingFailed(path);
        return;
    }
    connect(writer.get(), &VideoWriter::finished, this, &LibcameraSource::writerFinished);
    m_videoPath = path;
    m_firstUs = -1;
    m_pausedUs = 0;
    m_lastUs = 0;
    m_resumeGap = false;
    m_paused = false;
    m_stopping = false;
    if (format.isValid()) {
        m_mic = new QAudioSource(mic, format, this);
        QIODevice *io = m_mic->start();
        if (io) {
            // Sound starts with the first frame and stops while paused, so
            // it keeps in step with the picture.
            connect(io, &QIODevice::readyRead, this, [this, io, writer] {
                const QByteArray pcm = io->readAll();
                if (m_recording && !m_paused && m_firstUs >= 0) {
                    writer->addAudio(pcm);
                }
            });
        }
    }
    {
        QMutexLocker locker(&m_lock);
        m_writer = std::move(writer);
    }
    m_recording = true;
    emit recordingChanged();
    emit recordedMsChanged();
}

void LibcameraSource::stopRecording()
{
    if (!m_recording) {
        return;
    }
    m_recording = false;
    m_paused = false;
    m_stopping = true;
    if (m_mic) {
        m_mic->stop();
        m_mic->deleteLater();
        m_mic = nullptr;
    }
    std::shared_ptr<VideoWriter> writer;
    {
        QMutexLocker locker(&m_lock);
        writer = m_writer;
    }
    if (writer) {
        writer->close();
    }
    emit recordingChanged();
}

void LibcameraSource::setPaused(bool paused)
{
    if (!m_recording || paused == m_paused) {
        return;
    }
    m_paused = paused;
    if (!paused) {
        m_resumeGap = m_firstUs >= 0;
    }
    emit recordingChanged();
}

void LibcameraSource::writerFinished(bool ok)
{
    std::shared_ptr<VideoWriter> done;
    {
        QMutexLocker locker(&m_lock);
        done.swap(m_writer);
    }
    // Let go of it once its signal has returned.
    QMetaObject::invokeMethod(this, [done] {}, Qt::QueuedConnection);
    if (ok && m_stopping) {
        emit recordingSaved(m_videoPath);
    } else {
        emit recordingFailed(m_videoPath);
    }
    m_stopping = false;
}
