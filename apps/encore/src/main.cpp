#include "mediaapp.h"

#include <QGuiApplication>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    return runMediaApp(app, QStringLiteral("org.wildos.Encore"), QStringLiteral("Encore"), QStringLiteral("WildEncore"));
}
