#include "scanner.h"

#include <QImage>
#include <QUrl>
#include <QVideoFrame>
#include <QtConcurrent/QtConcurrentRun>

#include <ZXing/ReadBarcode.h>

static QString decode(const QImage &gray)
{
    const ZXing::ImageView view(gray.constBits(), gray.width(), gray.height(),
                                ZXing::ImageFormat::Lum, int(gray.bytesPerLine()));
    const auto options = ZXing::ReaderOptions().setTryHarder(true).setTryRotate(true);
    const auto barcode = ZXing::ReadBarcode(view, options);
    return barcode.isValid() ? QString::fromStdString(barcode.text()) : QString();
}

CodeScanner::CodeScanner(QObject *parent)
    : QObject(parent)
{
    connect(&m_decode, &QFutureWatcher<QString>::finished, this, [this] {
        const QString found = m_decode.result();
        if (m_active && !found.isEmpty() && found != m_text) {
            m_text = found;
            emit textChanged();
        }
    });
}

void CodeScanner::setVideoSink(QVideoSink *sink)
{
    if (m_sink == sink) return;
    if (m_sink) disconnect(m_sink, nullptr, this, nullptr);
    m_sink = sink;
    if (m_sink) connect(m_sink, &QVideoSink::videoFrameChanged, this, &CodeScanner::onFrame);
    emit videoSinkChanged();
}

void CodeScanner::setActive(bool on)
{
    if (m_active == on) return;
    m_active = on;
    if (!on) clear();
    emit activeChanged();
}

void CodeScanner::clear()
{
    if (m_text.isEmpty()) return;
    m_text.clear();
    emit textChanged();
}

bool CodeScanner::isLink() const
{
    const QUrl u(m_text);
    return u.isValid() && QStringList({"http", "https", "mailto", "tel", "sms", "geo"}).contains(u.scheme().toLower());
}

void CodeScanner::onFrame(const QVideoFrame &frame)
{
    // Four looks a second is plenty for a code held still, and keeps the
    // processor free for the viewfinder.
    if (!m_active || m_decode.isRunning() || (m_last.isValid() && m_last.elapsed() < 250)) {
        return;
    }
    m_last.start();
    QImage image = frame.toImage();
    if (image.isNull()) return;
    if (image.width() > 1280) image = image.scaledToWidth(1280);
    m_decode.setFuture(QtConcurrent::run(decode, image.convertToFormat(QImage::Format_Grayscale8)));
}
