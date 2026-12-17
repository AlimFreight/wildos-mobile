// Wild OS Camera.
//
//   wild-camera [--secure]
//
// --secure is the camera the shell opens over the lock screen (power key
// pressed twice while locked): it shows only the photos it takes itself,
// opens nothing else, and quits as soon as it leaves the front, so the
// lock screen is all that is left behind it.
//
// Photos go to ~/Pictures/Camera and videos to ~/Videos/Camera. Neither
// ever carries a location.

#include "camerabackend.h"
#include "libcamerasource.h"
#include "platform.h"
#include "scanner.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QTimer>
#include <QQmlApplicationEngine>

#include <memory>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("wildos");
    app.setApplicationName("camera");
    app.setApplicationVersion(QStringLiteral(WILD_CAMERA_VERSION));
    app.setApplicationDisplayName(QObject::tr("Camera"));
    QCommandLineParser parser;
    parser.addOption({"secure", "Run over the lock screen: only this session's photos, nothing else opens."});
    parser.addHelpOption();
    parser.process(app);
    const bool secure = parser.isSet("secure");
    // Its own app id, so the shell knows this window may show while locked.
    app.setDesktopFileName(secure ? "org.wildos.Camera.Secure" : "org.wildos.Camera");

    if (secure) {
        // Once it has been in front, leaving the front for a moment (the
        // lock screen coming back) ends it.
        auto *leave = new QTimer(&app);
        leave->setSingleShot(true);
        leave->setInterval(700);
        QObject::connect(leave, &QTimer::timeout, &app, [&app] {
            if (app.applicationState() != Qt::ApplicationActive) {
                QCoreApplication::quit();
            }
        });
        auto wasActive = std::make_shared<bool>(false);
        QObject::connect(&app, &QGuiApplication::applicationStateChanged, &app,
                         [leave, wasActive](Qt::ApplicationState state) {
                             if (state == Qt::ApplicationActive) {
                                 *wasActive = true;
                                 leave->stop();
                             } else if (*wasActive) {
                                 leave->start();
                             }
                         });
    }

    Platform platform(false);
    CameraBackend backend(secure);
    qmlRegisterSingletonInstance("WildCamera.Backend", 1, 0, "Platform", &platform);
    qmlRegisterSingletonInstance("WildCamera.Backend", 1, 0, "Backend", &backend);
    qmlRegisterType<CodeScanner>("WildCamera.Backend", 1, 0, "CodeScanner");
    LibcameraSource libcamera;
    qmlRegisterSingletonInstance("WildCamera.Backend", 1, 0, "Libcamera", &libcamera);
    // The Camera switch going on hands the nodes over (wild-privacy-guard),
    // a moment after the setting is written: look again until they are
    // there, for a few seconds at most.
    QTimer rescan;
    rescan.setInterval(300);
    int rescans = 0;
    QObject::connect(&rescan, &QTimer::timeout, &app, [&] {
        libcamera.rescan();
        if (libcamera.count() > 0 || ++rescans >= 15) {
            rescan.stop();
        }
    });
    QObject::connect(&backend, &CameraBackend::privacyChanged, &app, [&] {
        if (backend.cameraAllowed() && libcamera.count() == 0) {
            rescans = 0;
            rescan.start();
        }
    });

    // Deleted before the application, or Qt Quick's image threads hang exit.
    auto engine = std::make_unique<QQmlApplicationEngine>();
    QObject::connect(engine.get(), &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine->loadFromModule("WildCamera", "Main");
    Platform::grabIfAsked(*engine);

    const int rc = app.exec();
    engine.reset();
    return rc;
}
