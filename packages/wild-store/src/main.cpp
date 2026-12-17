// wild-store: the Wild OS Store. Platform apps from the repositories the
// phone trusts, through the wild-apps runtime; the interface is QML on Wild.Ui.
//
//   wild-store [--open APP-ID] [--preview] [--screenshot FILE [--delay MS]]
//
// --open starts on an app's page (for links from elsewhere in the system).
// --preview draws the boards' status row and home indicator, and
// --screenshot saves the window to FILE and exits, for comparing the
// screens with the design outside wild-shell.

#include "android.h"
#include "sources.h"
#include "store.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSettings>
#include <QTimer>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("wild-store");
    app.setOrganizationName("wildos");
    app.setApplicationDisplayName("Store");
    app.setDesktopFileName("org.wildos.Store");

    QCommandLineParser args;
    args.addHelpOption();
    const QCommandLineOption openOption("open", "Start on this app's page.", "app-id");
    const QCommandLineOption previewOption("preview", "Draw the status row and home indicator.");
    const QCommandLineOption shotOption("screenshot", "Save the window to a PNG and exit.", "file");
    const QCommandLineOption delayOption("delay", "Wait this long before the screenshot.", "ms", "4000");
    args.addOptions({openOption, previewOption, shotOption, delayOption});
    args.process(app);

    auto *store = new Store(&app);
    qmlRegisterSingletonInstance("WildStore.Backend", 1, 0, "Store", store);
    qmlRegisterSingletonInstance("WildStore.Backend", 1, 0, "Android", new Android(&app));
    qmlRegisterSingletonInstance("WildStore.Backend", 1, 0, "Sources", new Sources(&app));

    auto engine = std::make_unique<QQmlApplicationEngine>();
    engine->rootContext()->setContextProperty("startApp", args.value(openOption));
    engine->rootContext()->setContextProperty("storePreview", args.isSet(previewOption));
    // Display and text size from Settings (docs/settings-keys.md).
    engine->rootContext()->setContextProperty(
        "storeTextScale", qBound(1.0, QSettings("wildos", "style").value("textScale", 1.0).toDouble(), 1.3));
    QObject::connect(engine.get(), &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine->loadFromModule("WildStore", "Main");

    if (args.isSet(shotOption) && !engine->rootObjects().isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
        const QString file = args.value(shotOption);
        QTimer::singleShot(args.value(delayOption).toInt(), &app, [window, file] {
            if (window) {
                window->grabWindow().save(file);
            }
            QCoreApplication::quit();
        });
    }

    const int rc = app.exec();
    // The engine goes before the application, or Qt Quick's image loader
    // thread can hold the exit forever.
    engine.reset();
    return rc;
}
