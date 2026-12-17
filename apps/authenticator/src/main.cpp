// SPDX-License-Identifier: GPL-3.0-or-later
#include "app.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("Authenticator");
    // The window's Wayland app id, so the shell knows which app it is.
    app.setDesktopFileName("org.wildos.Authenticator");

    Authenticator authenticator;
    // A link handed over on the command line, as Camera will once the
    // platform routes otpauth:// links to the app that handles them.
    for (const QString &arg : app.arguments().mid(1)) {
        if (arg.startsWith(u"otpauth://") || arg.startsWith(u"otpauth-migration://")) {
            authenticator.setPendingUri(arg);
        }
    }

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("auth", &authenticator);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("WildAuthenticator", "Main");
    return app.exec();
}
