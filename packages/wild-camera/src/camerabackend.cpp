#include "camerabackend.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJSValue>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

static QString photoDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/Camera";
}

static QString videoDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + "/Camera";
}

CameraBackend::CameraBackend(bool secure, QObject *parent)
    : QObject(parent)
    , m_secure(secure)
{
    m_shellConf = QSettings("wildos", "shell").fileName();
    QDir().mkpath(photoDir());
    QDir().mkpath(QFileInfo(m_shellConf).absolutePath());

    // The shell and Settings rewrite shell.conf by replacing it, which drops
    // a file watch, so watch the folder too and re-read after a moment.
    m_reread.setSingleShot(true);
    m_reread.setInterval(150);
    connect(&m_reread, &QTimer::timeout, this, [this] {
        readPrivacy();
        findLastCapture();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reread, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reread, qOverload<>(&QTimer::start));
    m_watcher.addPath(QFileInfo(m_shellConf).absolutePath());
    m_watcher.addPath(photoDir());
    readPrivacy();
    findLastCapture();

    // Named after the window's app id, so the shell reaches the camera that
    // is in front, the one over the lock screen included.
    auto bus = QDBusConnection::sessionBus();
    const QString name = secure ? QStringLiteral("org.wildos.Camera.Secure") : QStringLiteral("org.wildos.Camera");
    if (bus.registerService(name)) {
        bus.registerObject("/org/wildos/Camera", this, QDBusConnection::ExportScriptableSlots);
    }
}

QVariant CameraBackend::setting(const QString &key, const QVariant &fallback) const
{
    const QVariant value = QSettings("wildos", "camera").value(key, fallback);
    // QSettings gives "true" and "false" back as strings.
    if (fallback.typeId() == QMetaType::Bool) {
        return value.toBool();
    }
    if (fallback.typeId() == QMetaType::Int) {
        return value.toInt();
    }
    // A list from QML arrives as a variant list; one kept in the file as a
    // single entry comes back as a string.
    if (fallback.typeId() == QMetaType::QVariantList || fallback.typeId() == QMetaType::QStringList) {
        return value.toStringList();
    }
    return value;
}

bool CameraBackend::takePowerPress()
{
    // Written by the shell on a double press of the power key. Taken once,
    // and only while fresh, so a later visit to the camera takes nothing.
    QFile mark(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/wildos/camera-power-press");
    if (!mark.open(QIODevice::ReadOnly)) {
        return false;
    }
    const qint64 at = mark.readAll().trimmed().toLongLong();
    mark.close();
    mark.remove();
    return at > 0 && QDateTime::currentMSecsSinceEpoch() - at < 3000;
}

void CameraBackend::setSetting(const QString &key, const QVariant &value)
{
    // A JS array from QML arrives wrapped; QSettings would write the wrapper.
    const QVariant plain = value.canConvert<QJSValue>() ? value.value<QJSValue>().toVariant() : value;
    QSettings("wildos", "camera").setValue(key, plain);
}

bool CameraBackend::VolumeKey()
{
    if (QGuiApplication::applicationState() != Qt::ApplicationActive
        || !QSettings("wildos", "camera").value("volumeKeyShutter", true).toBool()) {
        return false;
    }
    emit shutterRequested();
    return true;
}

void CameraBackend::readPrivacy()
{
    if (QFileInfo::exists(m_shellConf) && !m_watcher.files().contains(m_shellConf)) {
        m_watcher.addPath(m_shellConf);
    }
    QSettings s("wildos", "shell");
    const bool camera = s.value("privacy/camera", true).toBool();
    const bool mic = s.value("privacy/microphone", true).toBool();
    if (camera != m_cameraAllowed || mic != m_microphoneAllowed) {
        m_cameraAllowed = camera;
        m_microphoneAllowed = mic;
        emit privacyChanged();
    }
}

void CameraBackend::allowCamera()
{
    if (m_secure) {
        return;
    }
    QSettings s("wildos", "shell");
    s.setValue("privacy/camera", true);
    s.sync();
    readPrivacy();
}

void CameraBackend::findLastCapture()
{
    // Locked: the newest photo on disk may not be one taken now.
    if (m_secure) {
        return;
    }
    const QFileInfoList files = QDir(photoDir()).entryInfoList({"*.jpg", "*.jpeg", "*.png"},
                                                               QDir::Files, QDir::Time);
    QString newest;
    for (const QFileInfo &fi : files) {
        if (fi.size() > 0) {
            newest = fi.absoluteFilePath();
            break;
        }
    }
    if (newest != m_lastCapture) {
        m_lastCapture = newest;
        emit lastCaptureChanged();
    }
}

QString CameraBackend::newPhotoPath() const
{
    QDir().mkpath(photoDir());
    return photoDir() + QDateTime::currentDateTime().toString("/'IMG_'yyyyMMdd_HHmmss_zzz'.jpg'");
}

QString CameraBackend::newVideoPath() const
{
    QDir().mkpath(videoDir());
    return videoDir() + QDateTime::currentDateTime().toString("/'VID_'yyyyMMdd_HHmmss'.mp4'");
}

void CameraBackend::captured(const QString &path)
{
    if (!path.isEmpty() && !m_sessionCaptures.contains(path)) {
        m_sessionCaptures.prepend(path);
    }
    if (!path.isEmpty() && path != m_lastCapture) {
        m_lastCapture = path;
        emit lastCaptureChanged();
    }
}

QString CameraBackend::thumbnail(const QString &path) const
{
    if (!path.endsWith(".mp4", Qt::CaseInsensitive)) {
        return path;
    }
    const QString poster = posterPath(path);
    return QFileInfo::exists(poster) ? poster : QString();
}

QString CameraBackend::posterPath(const QString &video)
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/posters/"
        + QFileInfo(video).completeBaseName() + ".jpg";
}

void CameraBackend::openInPhotos(const QString &path)
{
    if (m_secure) {
        return;
    }
    auto bus = QDBusConnection::sessionBus();
    if (bus.interface() && bus.interface()->isServiceRegistered("org.wildos.Photos")) {
        auto msg = QDBusMessage::createMethodCall("org.wildos.Photos", "/org/wildos/Photos",
                                                  "org.wildos.Photos", "Show");
        msg << path;
        bus.call(msg, QDBus::NoBlock);
        return;
    }
    const QString desktop = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, "org.wildos.Photos.desktop");
    if (!desktop.isEmpty()) {
        QProcess::startDetached("gio", {"launch", desktop, path});
    }
}

void CameraBackend::copyText(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}

void CameraBackend::openLink(const QString &url)
{
    if (m_secure) {
        return;
    }
    const QUrl u(url);
    // Only links a person would expect a code to hold; never local files.
    static const QStringList schemes = {"http", "https", "mailto", "tel", "sms", "geo"};
    if (u.isValid() && schemes.contains(u.scheme().toLower())) {
        QDesktopServices::openUrl(u);
    }
}
