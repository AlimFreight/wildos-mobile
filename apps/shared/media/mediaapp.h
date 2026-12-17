#pragma once

#include <QString>

class QGuiApplication;
class QQmlApplicationEngine;

// Starts what Reel and Encore share and hands it to QML as singletons in
// the app's own module: Engine, Streams, Store, Downloads, Session (MPRIS)
// and Device. Returns the exit code of the event loop.
int runMediaApp(QGuiApplication &app, const QString &appId, const QString &name, const QString &module);
