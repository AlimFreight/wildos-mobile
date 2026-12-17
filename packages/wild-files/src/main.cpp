// Wild OS Files: the folders and files stored on the phone.
//
//   wild-files [FOLDER]
//
// FOLDER opens at that folder; a file opens at the folder it is in. A
// second launch hands its FOLDER to the running app over D-Bus and exits.

#include "filelist.h"
#include "files.h"
#include "platform.h"
#include "thumbnails.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QUrl>

#include <memory>

static const char *kService = "org.wildos.Files";

// org.wildos.Files on the session bus: Show(path) brings the app forward
// and opens a folder.
class Launcher : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Files")
    Q_PROPERTY(QString initialPath MEMBER initialPath CONSTANT)
public:
    using QObject::QObject;
    QString initialPath;

public slots:
    void Show(const QString &path) { emit openRequested(path); }

signals:
    void openRequested(const QString &path);
};

// The folder to open for what was asked: a file opens where it is.
static QString folderFor(const QString &arg)
{
    if (arg.isEmpty()) {
        return {};
    }
    const QFileInfo fi(arg.startsWith("file://") ? QUrl(arg).toLocalFile() : arg);
    return fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
}

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("wildos");
    app.setApplicationName("files");
    app.setApplicationDisplayName(QObject::tr("Files"));
    app.setDesktopFileName("org.wildos.Files");

    QCommandLineParser parser;
    parser.addPositionalArgument("folder", "Folder to open.");
    parser.addHelpOption();
    parser.process(app);
    const QString path = folderFor(parser.positionalArguments().value(0));

    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && !bus.registerService(kService)) {
        auto msg = QDBusMessage::createMethodCall(kService, "/org/wildos/Files", kService, "Show");
        msg << path;
        bus.call(msg);
        return 0;
    }

    Platform platform;
    Files files;
    Launcher launcher;
    launcher.initialPath = path;
    bus.registerObject("/org/wildos/Files", &launcher, QDBusConnection::ExportAllSlots);

    qmlRegisterSingletonInstance("WildFiles.Backend", 1, 0, "Platform", &platform);
    qmlRegisterSingletonInstance("WildFiles.Backend", 1, 0, "Files", &files);
    qmlRegisterSingletonInstance("WildFiles.Backend", 1, 0, "Launcher", &launcher);
    qmlRegisterType<FileList>("WildFiles.Backend", 1, 0, "FileList");

    // Deleted before the application, or Qt Quick's image threads hang exit.
    auto engine = std::make_unique<QQmlApplicationEngine>();
    engine->addImageProvider("thumb", new ThumbnailProvider);
    QObject::connect(engine.get(), &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine->loadFromModule("WildFiles", "Main");
    Platform::grabIfAsked(*engine);

    const int rc = app.exec();
    engine.reset();
    return rc;
}

#include "main.moc"
