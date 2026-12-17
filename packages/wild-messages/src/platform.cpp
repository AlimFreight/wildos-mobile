#include "platform.h"

#include <QCoreApplication>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSettings>
#include <QTimer>

Platform::Platform(bool demo, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
{
    // The GNOME setting is the one the shell and accessibility settings use.
    QProcess p;
    p.start("gsettings", {"get", "org.gnome.desktop.interface", "enable-animations"});
    if (p.waitForFinished(1000)) {
        m_reducedMotion = QString::fromUtf8(p.readAllStandardOutput()).trimmed() == "false";
    }
    const QSettings style("wildos", "style");
    m_textScale = qBound(1.0, style.value("textScale", 1.0).toReal(), 1.3);
}

void Platform::grabIfAsked(QQmlApplicationEngine &engine)
{
    const QString file = qEnvironmentVariable("WILD_APP_GRAB");
    if (file.isEmpty()) {
        return;
    }
    const int delay = qEnvironmentVariableIntValue("WILD_APP_GRAB_DELAY");
    QTimer::singleShot(delay > 0 ? delay : 1500, &engine, [&engine, file] {
        const auto roots = engine.rootObjects();
        auto *window = roots.isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(roots.first());
        if (window) {
            window->grabWindow().save(file);
        }
        QCoreApplication::exit(window ? 0 : 1);
    });
}
