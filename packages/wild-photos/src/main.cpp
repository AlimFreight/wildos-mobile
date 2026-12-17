// Wild OS Photos: the library, the viewer and the share sheet.
//
//   wild-photos [--demo] [FILE]
//
// FILE opens that photo (the camera's last-photo button does this). A second
// launch hands its FILE to the running app over D-Bus and exits.
// --demo fills the share sheet with the people and apps drawn on the design
// board, for screenshots; it never changes what is shared or where.

#include "library.h"
#include "platform.h"
#include "sharer.h"
#include "thumbnails.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>

#include <memory>

static const char *kService = "org.wildos.Photos";

// org.wildos.Photos on the session bus: Show(path) brings the app forward
// and opens a photo.
class Launcher : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Photos")
    Q_PROPERTY(QString initialPath MEMBER initialPath CONSTANT)
public:
    using QObject::QObject;
    QString initialPath;

public slots:
    void Show(const QString &path) { emit openRequested(path); }

signals:
    void openRequested(const QString &path);
};

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("wildos");
    app.setApplicationName("photos");
    app.setApplicationDisplayName(QObject::tr("Photos"));
    app.setDesktopFileName("org.wildos.Photos");

    QCommandLineParser parser;
    parser.addOption({"demo", "Show the design board's people and apps in the share sheet."});
    parser.addPositionalArgument("file", "Photo to open.");
    parser.addHelpOption();
    parser.process(app);
    const QString file = parser.positionalArguments().value(0);
    const QString path = file.isEmpty() ? QString() : QFileInfo(file.startsWith("file://") ? QUrl(file).toLocalFile() : file).absoluteFilePath();

    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && !bus.registerService(kService)) {
        auto msg = QDBusMessage::createMethodCall(kService, "/org/wildos/Photos", kService, "Show");
        msg << path;
        bus.call(msg);
        return 0;
    }

    Platform platform(parser.isSet("demo"));
    PhotoLibrary library;
    Sharer sharer(platform.demo());
    Launcher launcher;
    launcher.initialPath = path;
    bus.registerObject("/org/wildos/Photos", &launcher, QDBusConnection::ExportAllSlots);

    qmlRegisterSingletonInstance("WildPhotos.Backend", 1, 0, "Platform", &platform);
    qmlRegisterSingletonInstance("WildPhotos.Backend", 1, 0, "Library", &library);
    qmlRegisterSingletonInstance("WildPhotos.Backend", 1, 0, "Sharer", &sharer);
    qmlRegisterSingletonInstance("WildPhotos.Backend", 1, 0, "Launcher", &launcher);
    qmlRegisterType<PhotoGrid>("WildPhotos.Backend", 1, 0, "PhotoGrid");
    qmlRegisterType<AlbumModel>("WildPhotos.Backend", 1, 0, "AlbumModel");

    // Deleted before the application, or Qt Quick's image threads hang exit.
    auto engine = std::make_unique<QQmlApplicationEngine>();
    engine->addImageProvider("thumb", new ThumbnailProvider);
    QObject::connect(engine.get(), &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine->loadFromModule("WildPhotos", "Main");
    Platform::grabIfAsked(*engine);

    const int rc = app.exec();
    engine.reset();
    return rc;
}

#include "main.moc"
