// Reads QR codes and barcodes from the viewfinder in Scan mode. Frames are
// decoded off the UI thread, a few a second, and nothing leaves the phone.
#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QPointer>
#include <QVideoSink>
#include <QElapsedTimer>

class CodeScanner : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVideoSink *videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QString text READ text NOTIFY textChanged)
    Q_PROPERTY(bool isLink READ isLink NOTIFY textChanged)
public:
    explicit CodeScanner(QObject *parent = nullptr);

    QVideoSink *videoSink() const { return m_sink; }
    void setVideoSink(QVideoSink *sink);
    bool active() const { return m_active; }
    void setActive(bool on);
    QString text() const { return m_text; }
    bool isLink() const;

    Q_INVOKABLE void clear();

signals:
    void videoSinkChanged();
    void activeChanged();
    void textChanged();

private:
    void onFrame(const QVideoFrame &frame);

    QPointer<QVideoSink> m_sink;
    bool m_active = false;
    QString m_text;
    QElapsedTimer m_last;
    QFutureWatcher<QString> m_decode;
};
