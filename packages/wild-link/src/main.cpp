// wild-link-agent: the phone link's feature modules in the person's
// session (agent.h). Started by the session as a user service.
//
//   wild-link-agent             run the agent
//   wild-link-agent --send FILE...
//                               send files to the paired computer through
//                               the running agent (the share target)

#include "agent.h"
#include "clipboard.h"
#include "modules.h"
#include "screen.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QFileInfo>
#include <QGuiApplication>
#include <QUrl>

int main(int argc, char *argv[])
{
    // No window ever: the clipboard needs a Wayland connection, nothing
    // more.
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QGuiApplication app(argc, argv);
    app.setApplicationName("wild-link-agent");
    app.setDesktopFileName("org.wildos.Link");

    const QStringList args = app.arguments().mid(1);
    if (args.value(0) == QLatin1String("--send")) {
        QStringList paths;
        for (const QString &a : args.mid(1)) {
            const QUrl url(a);
            paths << QFileInfo(url.isLocalFile() ? url.toLocalFile() : a).absoluteFilePath();
        }
        QDBusMessage msg = QDBusMessage::createMethodCall("org.wildos.LinkAgent", "/org/wildos/LinkAgent",
                                                          "org.wildos.LinkAgent", "SendFiles");
        msg << paths;
        const QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 10000);
        return reply.type() == QDBusMessage::ErrorMessage ? 1 : 0;
    }

    Agent agent;
    auto *clipboard = new Clipboard(&agent);
    agent.add(new Notifications(&agent));
    agent.add(new Texts(&agent));
    agent.add(new Telephony(&agent));
    agent.add(new SharedClipboard(&agent, clipboard));
    agent.add(new Share(&agent));
    agent.add(new Photos(&agent));
    agent.add(new Hotspot(&agent));
    agent.add(new FindMyPhone(&agent));
    agent.add(new Media(&agent));
    agent.add(new Battery(&agent));
    agent.add(new Connectivity(&agent));
    agent.add(new Screen(&agent));
    agent.add(new Lock(&agent));
    if (!agent.start()) {
        return 0;
    }
    return app.exec();
}
