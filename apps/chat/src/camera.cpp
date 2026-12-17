#include "camera.h"

#include "broker.h"

#include <QDateTime>
#include <QDir>
#include <QJsonObject>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QVideoFrame>

#include <cerrno>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace {

int xioctl(int fd, unsigned long req, void *arg)
{
    int r;
    do {
        r = ::ioctl(fd, req, arg);
    } while (r < 0 && errno == EINTR);
    return r;
}

uchar clamp(int v) { return uchar(v < 0 ? 0 : v > 255 ? 255 : v); }

}

Camera::Camera(QObject *parent)
    : QObject(parent)
{
}

Camera::~Camera()
{
    stop();
}

void Camera::setVideoSink(QVideoSink *sink)
{
    if (sink == m_sink) return;
    m_sink = sink;
    emit videoSinkChanged();
}

void Camera::start(const QString &reason)
{
    if (active() || m_starting) return;
    m_error.clear();
    m_starting = true;
    emit changed();
    Broker::call(this, {{"op", "camera"}, {"reason", reason}}, [this](const QJsonObject &r, int fd) {
        m_starting = false;
        if (!r.value("ok").toBool() || fd < 0) {
            if (fd >= 0) ::close(fd);
            m_error = r.value("error").toString("failed");
        } else if (!setup(fd)) {
            for (const Buffer &b : std::as_const(m_buffers)) ::munmap(b.start, b.length);
            m_buffers.clear();
            ::close(fd);
            m_error = "failed";
        }
        emit changed();
    });
}

// YUYV or MJPEG at up to 1280 by 720: every UVC camera and the kernel's test
// camera offer one of the two, and both turn into a QImage cheaply.
bool Camera::setup(int fd)
{
    v4l2_capability cap{};
    if (xioctl(fd, VIDIOC_QUERYCAP, &cap) < 0 || !(cap.device_caps & V4L2_CAP_STREAMING)) return false;
    v4l2_format fmt{};
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    bool ok = false;
    for (quint32 pix : {quint32(V4L2_PIX_FMT_YUYV), quint32(V4L2_PIX_FMT_MJPEG)}) {
        fmt.fmt.pix.width = 1280;
        fmt.fmt.pix.height = 720;
        fmt.fmt.pix.pixelformat = pix;
        fmt.fmt.pix.field = V4L2_FIELD_ANY;
        if (xioctl(fd, VIDIOC_S_FMT, &fmt) == 0 && fmt.fmt.pix.pixelformat == pix) {
            ok = true;
            break;
        }
    }
    if (!ok) return false;
    m_format = fmt.fmt.pix.pixelformat;
    m_width = int(fmt.fmt.pix.width);
    m_height = int(fmt.fmt.pix.height);
    m_stride = int(fmt.fmt.pix.bytesperline);

    v4l2_requestbuffers req{};
    req.count = 4;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    if (xioctl(fd, VIDIOC_REQBUFS, &req) < 0 || req.count < 2) return false;
    for (quint32 i = 0; i < req.count; i++) {
        v4l2_buffer b{};
        b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        b.memory = V4L2_MEMORY_MMAP;
        b.index = i;
        if (xioctl(fd, VIDIOC_QUERYBUF, &b) < 0) return false;
        void *p = ::mmap(nullptr, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, b.m.offset);
        if (p == MAP_FAILED) return false;
        m_buffers.append({p, b.length});
        if (xioctl(fd, VIDIOC_QBUF, &b) < 0) return false;
    }
    v4l2_buf_type t = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (xioctl(fd, VIDIOC_STREAMON, &t) < 0) return false;
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
    m_fd = fd;
    m_notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &Camera::readFrame);
    return true;
}

QImage Camera::decode(const uchar *data, qsizetype size) const
{
    if (m_format == V4L2_PIX_FMT_MJPEG) return QImage::fromData(data, int(size), "JPEG");
    QImage img(m_width, m_height, QImage::Format_RGB32);
    for (int y = 0; y < m_height; y++) {
        const uchar *in = data + y * m_stride;
        auto *out = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x + 1 < m_width; x += 2, in += 4) {
            const int u = in[1] - 128, v = in[3] - 128;
            for (int k = 0; k < 2; k++) {
                const int c = (in[k * 2] - 16) * 298;
                out[x + k] = qRgb(clamp((c + 409 * v + 128) >> 8), clamp((c - 100 * u - 208 * v + 128) >> 8),
                                  clamp((c + 516 * u + 128) >> 8));
            }
        }
    }
    return img;
}

void Camera::readFrame()
{
    v4l2_buffer b{};
    b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    b.memory = V4L2_MEMORY_MMAP;
    if (xioctl(m_fd, VIDIOC_DQBUF, &b) < 0) return;
    m_last = decode(static_cast<const uchar *>(m_buffers.at(b.index).start), b.bytesused);
    xioctl(m_fd, VIDIOC_QBUF, &b);
    if (m_sink && !m_last.isNull()) m_sink->setVideoFrame(QVideoFrame(m_last));
}

void Camera::capture()
{
    if (m_last.isNull()) return;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/camera";
    QDir().mkpath(dir);
    const QString path = dir + "/IMG_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".jpg";
    // Written fresh from pixels, so it carries no camera or place details.
    if (m_last.save(path, "JPEG", 90)) emit captured(path);
}

void Camera::stop()
{
    if (m_fd < 0) return;
    delete m_notifier;
    m_notifier = nullptr;
    v4l2_buf_type t = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    xioctl(m_fd, VIDIOC_STREAMOFF, &t);
    for (const Buffer &b : std::as_const(m_buffers)) ::munmap(b.start, b.length);
    m_buffers.clear();
    ::close(m_fd);
    m_fd = -1;
    m_last = {};
    emit changed();
}
