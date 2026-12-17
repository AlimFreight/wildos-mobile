#include "app.h"
#include "branding.h"
#include "engine.h"
#include "notifier.h"

#include <QCommandLineParser>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QThread>

#include <memory>
#include <sys/stat.h>

extern "C" int zg_keepalive_probe(bool staging, unsigned long long seconds);

namespace {
const char *IFACE = "org.wildos.Zignal.App";
}

// One copy of the app owns its id on the session bus (the sandbox's D-Bus
// filter lets an app own only its own id), and only that copy has the
// database and Signal's connection open. Two kinds of copy exist:
//
// - the receiver (`--background`, platform level 2): no window, started by
//   the runtime at login and whenever the window's copy ends;
// - the window's copy, started from the launcher, a notification or a share.
//
// A window's copy that finds the receiver asks it to hand over: the
// receiver closes the database, releases the id and exits (systemd does not
// restart a clean exit), telling the window which conversation a tapped
// notification was for. A window's copy that finds another window's copy
// asks it to come forward, passes on any share, and exits.
class Activation : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Zignal.App")
public:
    Activation(QObject *parent, SignalEngine *engine) : QDBusAbstractAdaptor(parent), m_engine(engine) {}

public slots:
    // Returns true if this copy was the receiver and has handed over, with
    // the conversation to open (empty for none) in `thread`.
    bool HandOver(QString &thread)
    {
        Shell *shell = Shell::instance();
        if (!shell->receiver()) {
            return false;
        }
        thread = shell->openThread();
        m_engine->stop();
        QDBusConnection::sessionBus().unregisterService(QStringLiteral(ZIGNAL_APP_ID));
        QMetaObject::invokeMethod(qApp, [] { QCoreApplication::exit(0); }, Qt::QueuedConnection);
        return true;
    }

    void Activate(const QString &thread, const QString &shareDir)
    {
        Shell *shell = Shell::instance();
        if (!shareDir.isEmpty()) {
            shell->setShareDir(shareDir);
        }
        if (!thread.isEmpty()) {
            shell->requestThread(thread);
        } else {
            emit shell->raiseRequested();
        }
    }

private:
    SignalEngine *m_engine;
};

// Takes the app id from whoever has it. Returns false if this copy should
// exit because another window's copy is already on screen.
static bool claimBus(QDBusConnection &bus, const QString &shareDir, QString *threadFromReceiver)
{
    const QString name = QStringLiteral(ZIGNAL_APP_ID);
    if (!bus.isConnected() || !bus.interface()->isServiceRegistered(name)) {
        return true;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(name, "/", IFACE, "HandOver");
    const QDBusMessage reply = bus.call(call, QDBus::Block, 5000);
    const bool handed = reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()
                        && reply.arguments().at(0).toBool();
    if (!handed) {
        QDBusMessage activate = QDBusMessage::createMethodCall(name, "/", IFACE, "Activate");
        activate << QString() << shareDir;
        bus.call(activate, QDBus::Block, 3000);
        return false;
    }
    if (reply.arguments().size() > 1) {
        *threadFromReceiver = reply.arguments().at(1).toString();
    }
    // The receiver releases the id as it closes; wait for that, briefly.
    QElapsedTimer t;
    t.start();
    while (bus.interface()->isServiceRegistered(name) && t.elapsed() < 5000) {
        QThread::msleep(50);
    }
    return true;
}

static bool hasArg(int argc, char *argv[], const char *flag)
{
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], flag) == 0) {
            return true;
        }
    }
    return false;
}

int main(int argc, char *argv[])
{
    // Everything the app writes (the database, voice notes) is for this app only.
    ::umask(077);
    // The probe runs before Qt so that nothing but the socket wakes the process.
    for (int i = 1; i + 1 < argc; ++i) {
        if (qstrcmp(argv[i], "--keepalive-probe") == 0) {
            return zg_keepalive_probe(qEnvironmentVariable("ZIGNAL_SERVERS") == u"staging",
                                      QByteArray(argv[i + 1]).toULongLong());
        }
    }

    // The receiver needs no display: Qt Core only, no QML, so it stays well
    // inside the background cap.
    const bool receiver = hasArg(argc, argv, "--background") || hasArg(argc, argv, "--receiver");
    std::unique_ptr<QCoreApplication> app(receiver ? new QCoreApplication(argc, argv)
                                                   : new QGuiApplication(argc, argv));
    app->setApplicationName(QStringLiteral(ZIGNAL_APP_NAME));
    app->setOrganizationName(QStringLiteral(ZIGNAL_APP_ID));
    app->setApplicationVersion(QStringLiteral(ZIGNAL_APP_VERSION));
    if (!receiver) {
        QGuiApplication::setDesktopFileName(QStringLiteral(ZIGNAL_APP_ID));
        // Handing back to the receiver closes the window first.
        QGuiApplication::setQuitOnLastWindowClosed(false);
    }

    QCommandLineParser args;
    args.addHelpOption();
    QCommandLineOption backgroundOpt("background", "Run without a window, receiving messages (platform level 2).");
    QCommandLineOption receiverOpt("receiver", "The same as --background.");
    QCommandLineOption shareOpt("share", "Open with what was shared, a folder the runtime filled.", "folder");
    QCommandLineOption probeOpt("keepalive-probe",
                                "Hold Signal's unauthenticated websocket open for SECONDS and exit (measuring idle cost).",
                                "seconds");
    args.addOptions({backgroundOpt, receiverOpt, shareOpt, probeOpt});
    args.process(*app);
    const QString shareDir = args.value(shareOpt);

    auto bus = QDBusConnection::sessionBus();
    QString threadFromReceiver;
    if (receiver) {
        // A receiver started while a window's copy runs has nothing to do.
        if (bus.isConnected() && bus.interface()->isServiceRegistered(QStringLiteral(ZIGNAL_APP_ID))) {
            return 0;
        }
    } else if (!claimBus(bus, shareDir, &threadFromReceiver)) {
        return 0;
    }

    // Voice notes are recorded here before they are sent.
    QDir::home().mkpath(QStringLiteral("voice"));
    Shell shell;
    shell.setReceiver(receiver);
    if (!shareDir.isEmpty()) {
        shell.setShareDir(shareDir);
    }
    SignalEngine signal;
    new Activation(&shell, &signal);
    if (bus.isConnected()) {
        bus.registerObject("/", &shell);
        bus.registerService(QStringLiteral(ZIGNAL_APP_ID));
    }
    Notifier notifier;
    signal.start();
    QObject::connect(app.get(), &QCoreApplication::aboutToQuit, &signal, &SignalEngine::stop);

    if (receiver) {
        return app->exec();
    }

    // QML uses the instances made here, not copies of its own.
    qmlRegisterSingletonInstance("Zignal", 1, 0, "Signal", &signal);
    qmlRegisterSingletonInstance("Zignal", 1, 0, "Shell", &shell);
    Branding branding;
    Prefs prefs;
    qmlRegisterSingletonInstance("Zignal", 1, 0, "Branding", &branding);
    qmlRegisterSingletonInstance("Zignal", 1, 0, "Prefs", &prefs);
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, app.get(),
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Zignal", "Main");
    if (!threadFromReceiver.isEmpty()) {
        shell.requestThread(threadFromReceiver);
    }

    // The window closed (Back on the first page): hand back and end.
    QObject::connect(qGuiApp, &QGuiApplication::lastWindowClosed, &shell, &Shell::handBack);
    return app->exec();
}

#include "main.moc"
