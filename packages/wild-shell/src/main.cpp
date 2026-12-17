// wild-shell: the Wild OS phone shell. Runs on Phoc as a set of layer-shell
// surfaces (home, status bar, gesture bar, overlays); see qml/Main.qml.

#include "apps.h"
#include "auth.h"
#include "calls.h"
#include "fingerprint.h"
#include "haptics.h"
#include "inhibit.h"
#include "keyring.h"
#include "linkapprovals.h"
#include "screenshot.h"
#include "homelayout.h"
#include "favourites.h"
#include "autobrightness.h"
#include "hwswitches.h"
#include "geoclueagent.h"
#include "media.h"
#include "usage.h"
#include "focus.h"
#include "emergencyalerts.h"
#include "clipboardnotice.h"
#include "notifications.h"
#include "screencolour.h"
#include "screenrecorder.h"
#include "sounds.h"
#include "perfstate.h"
#include "permissions.h"
#include "power.h"
#include "screensaver.h"
#include "shellstate.h"
#include "style.h"
#include "system.h"
#include "toplevels.h"
#include "windowcontrol.h"
#include "keyboardstate.h"
#include "quicksettings.h"
#include "rotation.h"
#include "testhooks.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTimer>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickImageProvider>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>

#include <memory>

// Icons from the system theme for apps without a Wild OS pebble icon.
// An app's icon file in the hicolor theme or pixmaps, searched in the user's
// data folder first and then the system's, largest scalable form first.
static QString findIconFile(const QString &name)
{
    QStringList bases = {QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)};
    bases += QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    static const QStringList sizes = {"scalable", "512x512", "256x256", "192x192", "128x128", "96x96", "64x64", "48x48"};
    for (const QString &base : std::as_const(bases)) {
        for (const QString &sz : sizes) {
            for (const char *ext : {".svg", ".png"}) {
                const QString f = base + "/icons/hicolor/" + sz + "/apps/" + name + ext;
                if (QFileInfo::exists(f)) {
                    return f;
                }
            }
        }
        for (const char *ext : {".svg", ".png"}) {
            const QString f = base + "/pixmaps/" + name + ext;
            if (QFileInfo::exists(f)) {
                return f;
            }
        }
    }
    return QString();
}

class AppIconProvider : public QQuickImageProvider
{
public:
    AppIconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}

    QPixmap requestPixmap(const QString &source, QSize *size, const QSize &requested) override
    {
        const QSize want = requested.isValid() ? requested : QSize(128, 128);
        // "?n" after the name only makes a changed icon a new image for Qt
        // Quick's cache (AppModel::iconSource).
        const QString id = source.section('?', 0, 0);
        // Desktop files may name an icon file directly.
        QIcon icon;
        if (id.startsWith('/')) {
            icon = QIcon(id);
        } else {
            // The files first: Qt reads the icon theme's index once and keeps
            // what it found, so an app installed or updated after the shell
            // started (from the Store, into the user's own data folder) is
            // missed or shown as it was.
            const QString file = findIconFile(id);
            icon = file.isEmpty() ? QIcon::fromTheme(id) : QIcon(file);
        }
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

// Builds the QML engine. In development it loads the QML from the repo.
// The caller owns it and must delete it before the QGuiApplication: deleted
// as a child of the application, it waits forever on Qt Quick's image loader
// thread and the process never exits.
static std::unique_ptr<QQmlApplicationEngine> createEngine(const QString &devImport)
{
    auto engine = std::make_unique<QQmlApplicationEngine>();
    engine->addImageProvider("appicon", new AppIconProvider);
    if (auto *windows = qApp->findChild<ToplevelModel *>()) {
        engine->addImageProvider("thumbnail", new ThumbnailProvider(windows));
    }
    if (devImport.isEmpty()) {
        QObject::connect(engine.get(), &QQmlApplicationEngine::objectCreationFailed, qApp,
                         [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    } else {
        engine->addImportPath(devImport);
    }
    engine->loadFromModule("WildShell", "Main");
    return engine;
}

// Development only: exits with RELOAD_EXIT when a QML file changes, and
// tools/dev-shell-inner.sh starts the shell again. A fresh process is the
// only reload that is always clean: QQmlEngine::clearSingletons() also
// clears Qt's own Qt object. Polls, because file change notifications do
// not cross from Windows into WSL.
constexpr int RELOAD_EXIT = 42;

class DevReloader : public QObject
{
public:
    DevReloader(const QString &dir, QObject *parent) : QObject(parent), m_dir(dir)
    {
        m_stamp = stamp();
        auto *timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, [this] {
            if (stamp() != m_stamp) {
                qInfo("QML changed, reloading");
                QCoreApplication::exit(RELOAD_EXIT);
            }
        });
        timer->start(400);
    }

private:
    qint64 stamp() const
    {
        qint64 latest = 0;
        for (const QFileInfo &fi : QDir(m_dir).entryInfoList({"*.qml"}, QDir::Files)) {
            latest = qMax(latest, fi.lastModified().toMSecsSinceEpoch());
        }
        return latest;
    }

    QString m_dir;
    qint64 m_stamp = 0;
};

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("wild-shell");
    app.setOrganizationName("wildos");
    QIcon::setThemeName("Adwaita");
    // Flatpak apps install their icons into its exports, which are not on
    // XDG_DATA_DIRS in the phone session (see AppModel::reload).
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths()
                               << QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                                      + "/flatpak/exports/share/icons"
                               << "/var/lib/flatpak/exports/share/icons");
    QQuickWindow::setDefaultAlphaBuffer(true);

    auto *system = new System(&app);
    // GeoClue answers no app until an agent has registered (geoclueagent.h).
    new GeoClueAgent(system, &app);
    auto *apps = new AppModel(&app);
    auto *toplevels = new ToplevelModel(&app);
    auto *notifications = new NotificationModel(&app);
    auto *sounds = new Sounds(&app);
    QObject::connect(notifications, &NotificationModel::alert, sounds, &Sounds::notification);
    // Settings > Notifications > Flash notifications: the rear LED blinks
    // twice for every notification that alerts, unless the torch is on.
    QObject::connect(notifications, &NotificationModel::alert, system, [system] {
        if (!system->hasTorch() || system->torch()
            || !QSettings("wildos", "shell").value("notifications/flash", false).toBool()) {
            return;
        }
        for (int i = 0; i < 4; ++i) {
            QTimer::singleShot(i * 160, system, [system, i] {
                // Only if nobody turned the torch on in the meantime.
                if (i % 2 == 0 && system->torch()) {
                    return;
                }
                system->pulseTorch(i % 2 == 0);
            });
        }
    });
    // The long-press menu has closed by the time wild-apps answers, so a
    // refusal would otherwise say nothing and the app just stays.
    QObject::connect(apps, &AppModel::uninstallFinished, notifications, [=](const QString &id, bool ok) {
        if (ok) {
            return;
        }
        notifications->Notify(QCoreApplication::translate("main", "Apps"), 0,
                              QStringLiteral("qrc:/qt/qml/WildShell/assets/icons/store.svg"),
                              QCoreApplication::translate("main", "%1 was not uninstalled").arg(apps->name(id)),
                              QCoreApplication::translate("main", "Try again from App info in Settings."),
                              {}, {}, 8000);
    });
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Sounds", sounds);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "ScreenColour", new ScreenColour(&app));
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "ScreenRecorder", new ScreenRecorder(notifications, &app));
    auto *auth = new Auth(&app);
    // The PIN opens the login keyring; gnome-keyring never prompts.
    auto *keyring = new Keyring(&app);
    if (!keyring->registerPrompter()) {
        qWarning("could not take over the keyring prompter; gnome-keyring may show its own unlock dialog");
    }
    auth->setKeyring(keyring);
    auto *screensaver = new ScreenSaver(&app);
    auto *style = new Style(&app);
    auto *homeLayout = new HomeLayout(&app);
    auto *media = new Media(&app);
    auto *windowControl = new WindowControl(&app);
    auto *keyboard = new KeyboardState(&app);
    auto *quickSettings = new QuickSettings(&app);
    QObject::connect(system, &System::settingsChanged, quickSettings, &QuickSettings::loadLayout);
    auto *permissions = new Permissions(toplevels, &app);
    auto *shellState = new ShellState;
    shellState->setParent(&app);
    toplevels->setShellState(shellState);

    // Screen timeout, power key and suspend, and the state file wildos-perfd
    // reads to freeze background apps.
    auto *calls = new Calls(&app);
    auto *power = new Power(system, screensaver, media, calls, shellState, &app);
    new AutoBrightness(system, power, &app);
    new HardwareSwitches(system, power, &app);
    power->setWindowControl(windowControl);
    auto *perfState = new PerfState(&app);
    perfState->follow(apps, toplevels, screensaver, power, media, calls);
    new UsageLog(perfState, power, &app);
    QObject::connect(power, &Power::screenOnChanged, notifications,
                     [=] { notifications->setScreenOn(power->screenOn()); });
    QObject::connect(power, &Power::screenOnChanged, system, [=] { system->setScreenOn(power->screenOn()); });
    system->setScreenOn(power->screenOn());
    QObject::connect(quickSettings, &QuickSettings::changed, system,
                     [=] { system->setSaver(quickSettings->powerSaver()); });
    QObject::connect(power, &Power::resumed, notifications, &NotificationModel::wakeSnoozed);
    // Not sent in Do not disturb or for blocked apps, so neither wakes it.
    QObject::connect(notifications, &NotificationModel::arrived, power, &Power::notificationArrived);
    QObject::connect(power, &Power::screenOnChanged, notifications, [=] {
        if (power->screenOn()) {
            notifications->wakeSnoozed();
        }
    });

    // Do not disturb lives in shell.conf so Settings and the shell share it.
    notifications->setProperty("doNotDisturb", system->doNotDisturb());
    QObject::connect(system, &System::settingsChanged, notifications,
                     [=] { notifications->setProperty("doNotDisturb", system->doNotDisturb()); });

    if (!notifications->registerOnBus()) {
        qWarning("another notification server is running; notifications will not reach the shell");
    }
    if (!screensaver->registerOnBus()) {
        qWarning("could not own org.gnome.ScreenSaver; idle and power key locking will not work");
    }
    if (!permissions->registerOnBus()) {
        qWarning("could not own org.wildos.Shell.Portal; apps cannot ask for permissions");
    }
    // Apps and browsers that keep the screen on with org.freedesktop.ScreenSaver.
    if (!(new ScreenSaverInhibit(&app))->registerOnBus()) {
        qInfo("org.freedesktop.ScreenSaver is answered elsewhere; its inhibitors still reach gnome-session");
    }

    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "System", system);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Apps", apps);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Windows", toplevels);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Notifications", notifications);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Focus", new FocusMode(notifications, &app));
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "EmergencyAlerts", new EmergencyAlerts(&app));
    new ClipboardNotice(apps, notifications, &app);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Auth", auth);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "ScreenSaver", screensaver);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Style", style);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "HomeLayout", homeLayout);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Media", media);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Favourites", new Favourites(&app));
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "WindowControl", windowControl);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Keyboard", keyboard);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "QuickSettings", quickSettings);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Permissions", permissions);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Compositor", shellState);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Power", power);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "PerfState", perfState);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Calls", calls);
    auto *haptics = new Haptics(&app);
    QObject::connect(style, &Style::changed, haptics, &Haptics::reload);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Haptics", haptics);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Fingerprint", new Fingerprint(keyboard, &app));
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Screenshot", new Screenshot(&app));
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "Approvals", new LinkApprovals(&app));
    auto *rotation = new Rotation(&app);
    power->setRotation(rotation);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "ScreenRotation", rotation);
    qmlRegisterSingletonInstance("WildShell.Backend", 1, 0, "TestHooks", new TestHooks(rotation, &app));

    // Development: WILD_SHELL_DEV_IMPORT points at an import directory whose
    // WildShell module is the repo's qml/ folder (tools/dev-shell.sh sets
    // this up). The shell then loads its QML from there and reloads itself
    // whenever a file changes.
    const QString devImport = qEnvironmentVariable("WILD_SHELL_DEV_IMPORT");
    const auto engine = createEngine(devImport);
    if (!devImport.isEmpty()) {
        new DevReloader(devImport + "/WildShell/qml", &app);
    }
    perfState->watchWindows();

    // With the screen off nothing should tick: a running animation keeps the
    // render loop's timer firing about 50 times a second (seen 2026-11-28).
    // Five seconds after the screen goes off, name whatever still runs.
    auto *offCheck = new QTimer(&app);
    offCheck->setSingleShot(true);
    offCheck->setInterval(5000);
    QObject::connect(power, &Power::screenOnChanged, offCheck, [=] {
        if (power->screenOn()) {
            offCheck->stop();
        } else {
            offCheck->start();
        }
    });
    QObject::connect(offCheck, &QTimer::timeout, engine.get(), [e = engine.get()] {
        int found = 0;
        for (QObject *root : e->rootObjects()) {
            for (QObject *o : root->findChildren<QObject *>()) {
                const QMetaObject *mo = o->metaObject();
                const bool animation = o->inherits("QQuickAbstractAnimation");
                const bool timer = o->inherits("QQmlTimer");
                if (!animation && !timer) {
                    continue;
                }
                if (!o->property("running").toBool()) {
                    continue;
                }
                if (timer && (!o->property("repeat").toBool() || o->property("interval").toInt() >= 10000)) {
                    continue;
                }
                const QQmlContext *ctx = qmlContext(o);
                const QString where = ctx ? ctx->baseUrl().fileName() : QString();
                const QObject *owner = animation ? o->property("target").value<QObject *>() : nullptr;
                qWarning("screen off but still running: %s in %s%s%s", mo->className(), qPrintable(where),
                         owner ? " on " : "", owner ? owner->metaObject()->className() : "");
                ++found;
            }
        }
        if (found == 0) {
            qInfo("screen off: no animation or fast timer running");
        }
    });

    // Phoc shows a spinner until the shell says it is up.
    shellState->reportUp();

    return app.exec();
}
