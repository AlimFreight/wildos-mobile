// SPDX-License-Identifier: GPL-3.0-or-later
// Wild OS Calendar.
//
//   wild-calendar [FILE.ics]
//
// A .ics file given on the command line (an invitation opened from Files
// or a download) is offered for import.
#include "store.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSettings>
#include <QTimer>
#include <QUrl>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("Calendar");
    // The window's Wayland app id, so the shell knows which app it is.
    app.setDesktopFileName("org.wildos.Calendar");

    Store store;
    QString offered;
    for (const QString &arg : app.arguments().mid(1)) {
        if (arg.endsWith(QLatin1String(".ics"), Qt::CaseInsensitive)) {
            offered = arg.startsWith(QLatin1String("file:")) ? QUrl(arg).toLocalFile() : arg;
        }
    }

    // The person's text size and reduced motion, as other Wild OS apps read
    // them; inside the sandbox the files are not there and defaults apply.
    const QSettings style("wildos", "style");
    const qreal textScale = qBound(1.0, style.value("textScale", 1.0).toReal(), 1.3);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("Cal", &store);
    engine.rootContext()->setContextProperty("offeredFile", offered);
    engine.rootContext()->setContextProperty("appTextScale", textScale);
    engine.rootContext()->setContextProperty("appPreview", qEnvironmentVariableIntValue("WILD_APP_PREVIEW") == 1);
    engine.rootContext()->setContextProperty("appStartState", qEnvironmentVariable("WILD_APP_STATE"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("WildCalendar", "Main");

    // WILD_APP_GRAB=file.png saves the window after WILD_APP_GRAB_DELAY ms
    // and quits, to compare screens with the boards off the phone.
    const QString grab = qEnvironmentVariable("WILD_APP_GRAB");
    if (!grab.isEmpty()) {
        const int delay = qEnvironmentVariableIntValue("WILD_APP_GRAB_DELAY");
        QTimer::singleShot(delay > 0 ? delay : 1500, &engine, [&engine, grab] {
            const auto roots = engine.rootObjects();
            auto *window = roots.isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(roots.first());
            if (window) {
                window->grabWindow().save(grab);
            }
            QCoreApplication::exit(window ? 0 : 1);
        });
    }
    return app.exec();
}
