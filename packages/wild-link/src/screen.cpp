#include "screen.h"

#include <QImageReader>
#include <QJsonObject>
#include <QStandardPaths>

Screen::Screen(Agent *agent)
    : Module(agent)
{
}

void Screen::send()
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/wildos/home-preview.jpg";
    const QSize size = QImageReader(path).size();
    if (!size.isValid()) {
        agent()->send("wildos.screen", {{"unavailable", true}});
        return;
    }
    agent()->sendFile("wildos.screen", {{"width", size.width()}, {"height", size.height()}}, path);
}
