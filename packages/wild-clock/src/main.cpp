// Wild OS Clock: alarms, a timer and a stopwatch.
//
//   wild-clock [--ring WHAT]
//
// --ring shows the ringing screen for an alarm (its id) or "timer"; it is
// how wild-alarmd opens it, over the lock screen. A second launch hands its
// request to the running copy over D-Bus.

#include "clock.h"
#include "platform.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QQmlApplicationEngine>

#include <memory>

static const char *kService = "org.wildos.Clock";

// org.wildos.Clock on the session bus: Ring(what) and Show().
class Launcher : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Clock")
    Q_PROPERTY(QString ringing MEMBER ringing NOTIFY ringingChanged)
public:
    using QObject::QObject;
    QString ringing;

public slots:
    void Ring(const QString &what)
    {
        ringing = what;
        emit ringingChanged();
    }
    void Show() { emit showRequested(); }

signals:
    void ringingChanged();
    void showRequested();
};

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("wildos");
    app.setApplicationName("clock");
    app.setApplicationDisplayName(QObject::tr("Clock"));
    app.setDesktopFileName("org.wildos.Clock");

    QCommandLineParser parser;
    parser.addOption({"ring", "Show the ringing screen for an alarm id or timer.", "what"});
    parser.addHelpOption();
    parser.process(app);
    const QString ring = parser.value("ring");

    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && !bus.registerService(kService)) {
        QDBusMessage msg = ring.isEmpty()
            ? QDBusMessage::createMethodCall(kService, "/org/wildos/Clock", kService, "Show")
            : QDBusMessage::createMethodCall(kService, "/org/wildos/Clock", kService, "Ring");
        if (!ring.isEmpty()) {
            msg << ring;
        }
        bus.call(msg);
        return 0;
    }

    Platform platform(false);
    Clock clock;
    Launcher launcher;
    launcher.ringing = ring;
    bus.registerObject("/org/wildos/Clock", &launcher, QDBusConnection::ExportAllSlots);

    qmlRegisterSingletonInstance("WildClock.Backend", 1, 0, "Platform", &platform);
    qmlRegisterSingletonInstance("WildClock.Backend", 1, 0, "Clock", &clock);
    qmlRegisterSingletonInstance("WildClock.Backend", 1, 0, "Launcher", &launcher);

    auto engine = std::make_unique<QQmlApplicationEngine>();
    QObject::connect(engine.get(), &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine->loadFromModule("WildClock", "Main");
    Platform::grabIfAsked(*engine);
    const int rc = app.exec();
    engine.reset();
    return rc;
}

#include "main.moc"
