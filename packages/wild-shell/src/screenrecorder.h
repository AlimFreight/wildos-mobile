#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>

class QProcess;
class NotificationModel;

// Screen recording, from the quick controls' Screen record tile: wf-recorder
// copies the screen through wlr-screencopy and encodes H.264 with x264 at
// veryfast, as the camera records, to ~/Videos/Screen recordings. No sound:
// the microphone is never taken without asking. Stopping (the tile again, or
// the red time in the status bar) ends it with SIGINT so the file is closed
// properly, then says where it went.
class ScreenRecorder : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(int seconds READ seconds NOTIFY secondsChanged)
public:
    explicit ScreenRecorder(NotificationModel *notifications, QObject *parent = nullptr);
    ~ScreenRecorder() override;

    bool available() const;
    bool recording() const { return m_process != nullptr; }
    int seconds() const { return m_seconds; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    // From the tile: the shell closes the pull-down first, so it is not in
    // the recording, then starts.
    Q_INVOKABLE void requestStart() { emit startRequested(); }

signals:
    void recordingChanged();
    void startRequested();
    void secondsChanged();
    void saved(const QString &path);
    void failed(const QString &message);

private:
    void openInPhotos(const QString &path);

    NotificationModel *m_notifications;
    // The saved notices still showing, by id, and the video each is for.
    QHash<uint, QString> m_notices;
    QProcess *m_process = nullptr;
    QString m_path;
    QElapsedTimer m_clock;
    QTimer m_tick;
    int m_seconds = 0;
};
