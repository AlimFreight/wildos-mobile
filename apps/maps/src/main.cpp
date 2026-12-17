#include "maps.h"

#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QSurfaceFormat>

int main(int argc, char *argv[])
{
    // CoMaps draws with OpenGL ES 3 in contexts of its own that share
    // textures with Qt Quick's, and expects its calls on one thread: the
    // basic render loop keeps Qt Quick on the GUI thread too.
    // CoMaps takes the map's label language from LANGUAGE, LC_ALL,
    // LC_MESSAGES or LANG and stops if none names a language. A session
    // with no locale set (the plain C locale) means English.
    const QByteArray lang = qgetenv("LANGUAGE") + qgetenv("LC_ALL") + qgetenv("LC_MESSAGES") + qgetenv("LANG");
    if (lang.isEmpty() || lang.startsWith("C") || lang.startsWith("POSIX")) {
        qputenv("LANGUAGE", "en");
    }

    QSurfaceFormat fmt;
    fmt.setRenderableType(QSurfaceFormat::OpenGLES);
    fmt.setVersion(3, 0);
    fmt.setDepthBufferSize(16);
    fmt.setAlphaBufferSize(8);
    QSurfaceFormat::setDefaultFormat(fmt);
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    qputenv("QSG_RENDER_LOOP", "basic");

    QGuiApplication app(argc, argv);
    app.setApplicationName("Maps");
    app.setOrganizationName("Wild OS");
    // The window's Wayland app id, so the shell knows which app it is.
    app.setDesktopFileName("org.wildos.Maps");

    // Read-only styles and symbols from the bundle; downloaded maps,
    // settings and saved places in the app's own home. Inside the sandbox
    // ~ is the app's data directory, so nothing else on the phone is in reach.
    const QString home = QDir::home().filePath("maps");
    QDir().mkpath(home);
    qputenv("MWM_RESOURCES_DIR", QDir(app.applicationDirPath()).absoluteFilePath("../share/data/").toUtf8());
    qputenv("MWM_WRITABLE_DIR", (home + "/").toUtf8());

    Maps::createFramework();
    int rc = 0;
    {
        QQmlApplicationEngine engine;
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                         [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
        engine.loadFromModule("WildMaps", "Main");
        rc = app.exec();
    }
    Maps::destroyFramework();
    return rc;
}
