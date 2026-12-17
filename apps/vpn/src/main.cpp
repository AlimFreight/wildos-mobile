// SPDX-License-Identifier: GPL-3.0-or-later
#include "vpn.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("VPN");
    // The window's Wayland app id, so the shell knows which app it is.
    app.setDesktopFileName("org.wildos.Vpn");
    Vpn vpn;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("vpn", &vpn);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("WildVpn", "Main");
    return app.exec();
}
