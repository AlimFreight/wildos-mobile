// wild-settings: the Wild OS Settings app.
//
//   wild-settings                       the Settings home page
//   wild-settings --page NAME           a section or page: wifi, devices, apps,
//                                       notifications, sound, modes, display, style,
//                                       privacy, location, passwords, battery, storage,
//                                       updates, backup, safety, accessibility, system,
//                                       about, computer and more (Main.qml pageFiles)
//   wild-settings --app-info DESKTOP-ID App info for one app
//   wild-settings --welcome             the first-run welcome
//   wild-settings --welcome-if-needed   the welcome, unless it was finished
//
// A second launch passes its arguments to the window already open.

#include "apps.h"
#include "bluetooth.h"
#include "device.h"
#include "fingerprint.h"
#include "instance.h"
#include "link.h"
#include "mobile.h"
#include "network.h"
#include "protection.h"
#include "secrets.h"
#include "sound.h"
#include "style.h"
#include "sys.h"
#include "updates.h"

#include <QGuiApplication>
#include <QIcon>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickImageProvider>
#include <QQuickWindow>
#include <QTimer>

#include <memory>

class AppIconProvider : public QQuickImageProvider
{
public:
    AppIconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}

    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requested) override
    {
        const QSize want = requested.isValid() ? requested : QSize(128, 128);
        QIcon icon = QIcon::fromTheme(id);
        if (icon.isNull()) {
            icon = QIcon::fromTheme("application-x-executable");
        }
        QPixmap pixmap = icon.pixmap(want);
        if (size) {
            *size = pixmap.size();
        }
        return pixmap;
    }
};

static bool reducedMotion()
{
    QProcess p;
    p.start("gsettings", {"get", "org.gnome.desktop.interface", "enable-animations"});
    return p.waitForFinished(1000) && p.readAllStandardOutput().trimmed() == "false";
}

int main(int argc, char *argv[])
{
    // Setup is its own window to the shell: always dark, upright, and not
    // the Settings app in recent apps.
    bool setup = false;
    for (int i = 1; i < argc; ++i) {
        const QByteArray a(argv[i]);
        setup = setup || a == "--welcome" || a == "--welcome-if-needed";
    }
    QGuiApplication::setDesktopFileName(setup ? "org.wildos.Settings.Welcome" : "org.wildos.Settings");
    QGuiApplication app(argc, argv);
    // The welcome fades out over home as it closes, which needs a window
    // with an alpha channel. Opaque pages still clear to their own colour.
    QQuickWindow::setDefaultAlphaBuffer(true);
    app.setApplicationName("wild-settings");
    app.setApplicationDisplayName("Settings");
    app.setOrganizationName("wildos");

    const QStringList args = app.arguments().mid(1);
    const bool shot = args.contains("--shot");

    // The welcome autostarts on every login; it only shows until finished.
    if (args.contains("--welcome-if-needed")) {
        StyleConfig style;
        if (style.welcomeDone()) {
            return 0;
        }
    }

    Instance instance;
    if (!shot && !instance.claim(args)) {
        return 0;
    }

    StyleConfig style;
    Network network;
    Sound sound;
    Device device;
    Protection protection;
    Updates updates;
    AppList apps;
    Sys sys;
    Bluetooth bluetooth;
    Secrets secrets;
    Fingerprint fingerprint;
    Link link;
    Mobile mobile;

    auto engine = std::make_unique<QQmlApplicationEngine>();
    engine->addImageProvider("appicon", new AppIconProvider);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Style", &style);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Network", &network);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Sound", &sound);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Device", &device);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Protection", &protection);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Updates", &updates);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Apps", &apps);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Instance", &instance);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Sys", &sys);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Bluetooth", &bluetooth);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Secrets", &secrets);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Fingerprint", &fingerprint);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Link", &link);
    qmlRegisterSingletonInstance("WildSettings.Backend", 1, 0, "Mobile", &mobile);
    qmlRegisterType<IniFile>("WildSettings.Backend", 1, 0, "IniFile");

    // Outside the shell (a development preview, or a screenshot to compare
    // with the boards) the window draws the boards' status row itself.
    const bool underShell = qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("Wild");
    engine->setInitialProperties({
        {"startArgs", args},
        {"previewChrome", shot || qEnvironmentVariableIsSet("WILD_SETTINGS_PREVIEW") || !underShell},
        {"reducedMotion", reducedMotion()},
        // WILD_MOTION_SCALE=8 slows every animation eightfold, for checking it.
        {"motionScale", qEnvironmentVariableIsSet("WILD_MOTION_SCALE") ? qBound(0.1, qEnvironmentVariable("WILD_MOTION_SCALE").toDouble(), 20.0) : 1.0},
    });
    QObject::connect(engine.get(), &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine->loadFromModule("WildSettings", "Main");
    if (engine->rootObjects().isEmpty()) {
        return 1;
    }

    auto *window = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
    QObject::connect(&instance, &Instance::openRequested, window, [window](const QStringList &more) {
        QMetaObject::invokeMethod(window, "openArgs", Q_ARG(QVariant, QVariant(more)));
        if (window->isActive()) {
            return;
        }
        // Without an activation token from whoever launched us, Phoc will not
        // bring an existing window forward. A window mapped again is a new
        // toplevel, which Phoc puts on top and focuses.
        if (qEnvironmentVariableIsEmpty("XDG_ACTIVATION_TOKEN") && QGuiApplication::platformName() == "wayland") {
            window->hide();
        }
        window->show();
        window->raise();
        window->requestActivate();
    });

    // --shot FILE [--shot-delay MS]: render the window to a file and quit.
    // For comparing pages with the design boards offscreen.
    if (shot) {
        const QString file = args.value(args.indexOf("--shot") + 1);
        const int delay = args.contains("--shot-delay") ? args.value(args.indexOf("--shot-delay") + 1).toInt() : 1500;
        QTimer::singleShot(delay, window, [window, file] {
            window->grabWindow().save(file);
            QCoreApplication::quit();
        });
    }

    const int code = app.exec();
    engine.reset();
    return code;
}
