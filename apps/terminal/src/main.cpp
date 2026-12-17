// SPDX-License-Identifier: GPL-3.0-or-later
#include "app.h"

#include <QDir>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("wildos");
    app.setApplicationName("Terminal");
    // The window's Wayland app id, so the shell knows which app it is.
    app.setDesktopFileName("org.wildos.Terminal");
    // JetBrains Mono, the Session board's face, comes with the app: the
    // phone has DejaVu Sans Mono only, which stays as the fallback.
    const QDir fonts(QCoreApplication::applicationDirPath() + "/../share/terminal/fonts");
    for (const QString &f : fonts.entryList({"*.ttf"}, QDir::Files)) {
        QFontDatabase::addApplicationFont(fonts.filePath(f));
    }
    App terminal;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("app", &terminal);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("WildTerminal", "Main");
    return app.exec();
}
