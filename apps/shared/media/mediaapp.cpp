#include "mediaapp.h"

#include "downloader.h"
#include "mpris.h"
#include "store.h"
#include "streamserver.h"
#include "ytengine.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <qqml.h>

// What the app needs from the phone around it, and small helpers QML has
// no way to do itself.
class MediaDevice : public QObject
{
    Q_OBJECT
    Q_PROPERTY(qreal textScale READ textScale CONSTANT)
    Q_PROPERTY(bool previewChrome READ previewChrome CONSTANT)
    Q_PROPERTY(QString startState READ startState CONSTANT)
    Q_PROPERTY(QString videosFolder READ videosFolder CONSTANT)
    Q_PROPERTY(QString musicFolder READ musicFolder CONSTANT)
    Q_PROPERTY(QString dataFolder READ dataFolder CONSTANT)
    Q_PROPERTY(qint64 startedMs READ startedMs CONSTANT)
public:
    explicit MediaDevice(QObject *parent) : QObject(parent) { m_clock.start(); }

    qreal textScale() const
    {
        const QSettings style("wildos", "style");
        return qBound(1.0, style.value("textScale", 1.0).toReal(), 1.3);
    }
    bool previewChrome() const { return qEnvironmentVariableIntValue("WILD_APP_PREVIEW") == 1; }
    QString startState() const { return qEnvironmentVariable("WILD_APP_STATE"); }
    QString videosFolder() const { return QStandardPaths::writableLocation(QStandardPaths::MoviesLocation); }
    QString musicFolder() const { return QStandardPaths::writableLocation(QStandardPaths::MusicLocation); }
    QString dataFolder() const { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation); }
    qint64 startedMs() const { return m_clock.elapsed(); }

    Q_INVOKABLE void copy(const QString &text) { QGuiApplication::clipboard()->setText(text); }
    // Through the OpenURI portal, the one way out of the sandbox for links.
    Q_INVOKABLE bool openUrl(const QString &url) { return QDesktopServices::openUrl(QUrl(url)); }
    Q_INVOKABLE bool exists(const QString &path) const { return QFileInfo::exists(path); }
    Q_INVOKABLE bool remove(const QString &path) { return QFile::remove(path); }
    Q_INVOKABLE QString fileUrl(const QString &path) const { return QUrl::fromLocalFile(path).toString(); }
    Q_INVOKABLE qint64 fileSize(const QString &path) const { return QFileInfo(path).size(); }
    Q_INVOKABLE QString safeName(const QString &title) const
    {
        QString s = title;
        s.replace(QRegularExpression(QStringLiteral("[/\\:*?\"<>|\x00-\x1f]")), QStringLiteral(" "));
        return s.simplified().left(120);
    }
    // Startup time, logged once the first frame is on screen.
    Q_INVOKABLE void markReady()
    {
        if (!m_ready) {
            m_ready = true;
            qInfo("ready in %lld ms", m_clock.elapsed());
        }
    }

private:
    QElapsedTimer m_clock;
    bool m_ready = false;
};

namespace {

void grabIfAsked(QQmlApplicationEngine &engine)
{
    const QString file = qEnvironmentVariable("WILD_APP_GRAB");
    if (file.isEmpty()) {
        return;
    }
    const int delay = qEnvironmentVariableIntValue("WILD_APP_GRAB_DELAY");
    QTimer::singleShot(delay > 0 ? delay : 1500, &engine, [&engine, file] {
        const auto roots = engine.rootObjects();
        auto *window = roots.isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(roots.first());
        if (window) {
            window->grabWindow().save(file);
        }
        QCoreApplication::exit(window ? 0 : 1);
    });
}

} // namespace

int runMediaApp(QGuiApplication &app, const QString &appId, const QString &name, const QString &module)
{
    app.setApplicationName(name);
    app.setOrganizationName(QString());
    // The window's Wayland app id, so the shell knows which app it is.
    app.setDesktopFileName(appId);

    auto *engineObj = new YtEngine(&app);
    auto *streams = new StreamServer(&app);
    auto *store = new Store(&app);
    auto *downloads = new Downloader(&app);
    auto *session = new Mpris(appId, name, &app);
    auto *device = new MediaDevice(&app);

    const QByteArray uri = module.toUtf8();
    qmlRegisterSingletonInstance(uri.constData(), 1, 0, "Engine", engineObj);
    qmlRegisterSingletonInstance(uri.constData(), 1, 0, "Streams", streams);
    qmlRegisterSingletonInstance(uri.constData(), 1, 0, "Store", store);
    qmlRegisterSingletonInstance(uri.constData(), 1, 0, "Downloads", downloads);
    qmlRegisterSingletonInstance(uri.constData(), 1, 0, "Session", session);
    qmlRegisterSingletonInstance(uri.constData(), 1, 0, "Device", device);

    QQmlApplicationEngine engine;
    engineObj->setJsEngine(&engine);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(module, "Main");
    grabIfAsked(engine);
    return app.exec();
}

#include "mediaapp.moc"
