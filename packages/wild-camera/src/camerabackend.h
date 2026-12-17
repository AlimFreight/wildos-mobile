// The parts of the camera that are not Qt Multimedia: where files go, the
// newest capture for the thumbnail, the privacy switches the shell keeps in
// shell.conf, and handing a capture to Photos.
#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QTimer>

class CameraBackend : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Camera")
    Q_PROPERTY(bool cameraAllowed READ cameraAllowed NOTIFY privacyChanged)
    Q_PROPERTY(bool microphoneAllowed READ microphoneAllowed NOTIFY privacyChanged)
    Q_PROPERTY(QString lastCapture READ lastCapture NOTIFY lastCaptureChanged)
    // Over the lock screen (--secure): only what this session took is shown,
    // nothing opens another app, and the privacy switch stays as it is.
    Q_PROPERTY(bool secure READ secure CONSTANT)
    Q_PROPERTY(QStringList sessionCaptures READ sessionCaptures NOTIFY lastCaptureChanged)
public:
    explicit CameraBackend(bool secure = false, QObject *parent = nullptr);

    bool cameraAllowed() const { return m_cameraAllowed; }
    bool microphoneAllowed() const { return m_microphoneAllowed; }
    QString lastCapture() const { return m_lastCapture; }
    bool secure() const { return m_secure; }
    QStringList sessionCaptures() const { return m_sessionCaptures; }

    // The same switch as the camera chip in quick controls.
    Q_INVOKABLE void allowCamera();

    // The camera's own settings, in camera.conf (docs/settings-keys.md).
    Q_INVOKABLE QVariant setting(const QString &key, const QVariant &fallback) const;
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);
    // Whether the camera came to the front from a double press of the power
    // key just now (Quick capture). Reading it uses it up.
    Q_INVOKABLE bool takePowerPress();

    Q_INVOKABLE QString newPhotoPath() const;
    Q_INVOKABLE QString newVideoPath() const;
    Q_INVOKABLE void captured(const QString &path);
    // What the last-capture thumbnail shows for path: the photo itself, or
    // a video's poster; empty when a video has none.
    Q_INVOKABLE QString thumbnail(const QString &path) const;
    // Where a video's poster, its first frame, is kept: in the cache, so
    // nothing extra lands beside the videos.
    static QString posterPath(const QString &video);
    Q_INVOKABLE void openInPhotos(const QString &path);
    Q_INVOKABLE void copyText(const QString &text);
    Q_INVOKABLE void openLink(const QString &url);

public slots:
    // The shell hands over a volume key while this camera is in front
    // (behaviour spec, Hardware buttons): a photo, unless volumeKeyShutter
    // in camera.conf is off. False and the shell steps the volume instead.
    Q_SCRIPTABLE bool VolumeKey();

signals:
    void privacyChanged();
    void shutterRequested();
    void lastCaptureChanged();

private:
    void readPrivacy();
    void findLastCapture();

    QString m_shellConf;
    bool m_cameraAllowed = false;
    bool m_microphoneAllowed = false;
    QString m_lastCapture;
    bool m_secure = false;
    QStringList m_sessionCaptures;
    QFileSystemWatcher m_watcher;
    QTimer m_reread;
};
