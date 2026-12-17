// Wild OS Messages: text messages, kept on the phone.
//
//   wild-messages [--daemon] [--demo] [--compose NUMBER] [--attach FILE]...
//
// --daemon starts without a window to receive texts in the background (the
// session starts it this way). A second launch hands its request to the
// running copy over D-Bus. --demo shows the prototype conversations from
// memory, for screenshots; it never touches the modem or the saved store.

#include "modem.h"
#include "platform.h"
#include "store.h"
#include "texts.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QFile>
#include <QJsonDocument>
#include <QFileInfo>
#include <QStandardPaths>
#include <QProcess>
#include <QThread>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QWindow>

#include <memory>

static const char *kService = "org.wildos.Messages";

// org.wildos.Messages on the session bus. Compose(number, attachments)
// opens a conversation (or a new message when number is empty).
class Launcher : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Messages")
    Q_PROPERTY(bool daemon MEMBER daemon CONSTANT)
    Q_PROPERTY(QString composeNumber MEMBER composeNumber CONSTANT)
    Q_PROPERTY(QStringList composeAttachments MEMBER composeAttachments CONSTANT)
    Q_PROPERTY(bool composeAsked MEMBER composeAsked CONSTANT)
public:
    using QObject::QObject;
    bool daemon = false;
    bool composeAsked = false;
    QString composeNumber;
    QStringList composeAttachments;

    Store *store = nullptr;
    Texts *texts = nullptr;

public slots:
    void Compose(const QString &number, const QStringList &attachments) { emit composeRequested(number, attachments); }
    void Show() { emit showRequested(); }

    // For the phone link agent (wild-link): texts on the paired computer.
    // Conversations() is the newest message of each thread; Thread() pages
    // back through one; SendText() sends as the Messages app would.
    QString Conversations() { return store ? store->linkConversations() : QStringLiteral("[]"); }
    QString Thread(int thread, qlonglong beforeMs, int count)
    {
        return store ? store->linkThread(thread, beforeMs, count) : QStringLiteral("[]");
    }
    bool SendText(const QString &number, const QString &text)
    {
        return store && texts && !number.trimmed().isEmpty() && texts->send(store->threadFor(number.trimmed()), text);
    }

signals:
    void composeRequested(const QString &number, const QStringList &attachments);
    void showRequested();
    // Every message added, received or sent, as Conversations() has them.
    void TextAdded(const QString &json);
};

// The copy that receives calls and texts must never be frozen in the background
// (D59). The session starts one; if it is missing, start one as a user
// service, outside the app scopes wildos-perfd freezes, and hand over to it.
static void ensureReceiver(QDBusConnection &bus, const char *service)
{
    if (!bus.interface() || bus.interface()->isServiceRegistered(service)) {
        return;
    }
    const QString exe = QCoreApplication::applicationFilePath();
    const QString unit = QFileInfo(exe).fileName() + "-receiver";
    if (!QProcess::startDetached("systemd-run", {"--user", "--collect", "--quiet", "-p", "Restart=on-failure",
                                                 "--unit=" + unit, exe, "--daemon"})) {
        return;
    }
    for (int i = 0; i < 30 && !bus.interface()->isServiceRegistered(service); i++) {
        QThread::msleep(100);
    }
}

// Whether Messages is what the person is looking at. The window stays
// active under home and the lock screen, so ask the shell, which writes the
// app on screen to perf-state (D42). Without the file, trust the window.
static bool shownByShell()
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/wildos/perf-state");
    if (!f.open(QIODevice::ReadOnly)) {
        return true;
    }
    const QString state = QString::fromUtf8(f.readAll());
    return state.contains(QStringLiteral("foreground=org.wildos.Messages\n")) && state.contains(QStringLiteral("screen=on"));
}

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("wildos");
    app.setApplicationName("messages");
    app.setApplicationDisplayName(QObject::tr("Messages"));
    app.setDesktopFileName("org.wildos.Messages");

    QCommandLineParser parser;
    parser.addOption({"daemon", "Start without a window and receive texts."});
    parser.addOption({"demo", "Show the prototype conversations, for screenshots. Sends nothing."});
    parser.addOption({"compose", "Open a conversation with NUMBER.", "number"});
    parser.addOption({"attach", "Attach FILE to the new message.", "file"});
    parser.addHelpOption();
    parser.process(app);
    const bool demo = parser.isSet("demo");
    const bool compose = parser.isSet("compose") || parser.isSet("attach");

    auto bus = QDBusConnection::sessionBus();
    if (!demo && !parser.isSet("daemon") && bus.isConnected()) {
        ensureReceiver(bus, kService);
    }
    if (!demo && bus.isConnected() && !bus.registerService(kService)) {
        if (parser.isSet("daemon")) {
            return 0;
        }
        QDBusMessage msg;
        if (compose) {
            msg = QDBusMessage::createMethodCall(kService, "/org/wildos/Messages", kService, "Compose");
            msg << parser.value("compose") << parser.values("attach");
        } else {
            msg = QDBusMessage::createMethodCall(kService, "/org/wildos/Messages", kService, "Show");
        }
        bus.call(msg);
        return 0;
    }
    if (demo) {
        qInfo("wild-messages: demo mode, sample conversations in memory; nothing is sent");
    }

    Platform platform(demo);
    Modem modem;
    Store store(demo);
    Texts texts(&modem, &store, demo);
    ThreadModel threads(&store);
    Launcher launcher;
    launcher.daemon = parser.isSet("daemon");
    launcher.composeAsked = compose;
    launcher.composeNumber = parser.value("compose");
    launcher.composeAttachments = parser.values("attach");
    launcher.store = &store;
    launcher.texts = &texts;
    QObject::connect(&store, &Store::messageAdded, &launcher, [&launcher, &store](int id) {
        const QJsonObject m = store.linkMessage(id);
        if (!m.isEmpty()) {
            emit launcher.TextAdded(QString::fromUtf8(QJsonDocument(m).toJson(QJsonDocument::Compact)));
        }
    });
    if (!demo) {
        bus.registerObject("/org/wildos/Messages", &launcher, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
    }
    app.setQuitOnLastWindowClosed(!launcher.daemon);

    qmlRegisterSingletonInstance("WildMessages.Backend", 1, 0, "Platform", &platform);
    qmlRegisterSingletonInstance("WildMessages.Backend", 1, 0, "Modem", &modem);
    qmlRegisterSingletonInstance("WildMessages.Backend", 1, 0, "Store", &store);
    qmlRegisterSingletonInstance("WildMessages.Backend", 1, 0, "Texts", &texts);
    qmlRegisterSingletonInstance("WildMessages.Backend", 1, 0, "Threads", &threads);
    qmlRegisterSingletonInstance("WildMessages.Backend", 1, 0, "Launcher", &launcher);
    qmlRegisterType<MessageModel>("WildMessages.Backend", 1, 0, "MessageModel");

    // Deleted before the application, or Qt Quick's image threads hang exit.
    auto engine = std::make_unique<QQmlApplicationEngine>();
    QObject::connect(engine.get(), &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine->loadFromModule("WildMessages", "Main");
    Platform::grabIfAsked(*engine);

    // A text that arrives while Messages is not in front gets a
    // notification from the shell.
    QObject::connect(&texts, &Texts::received, &app, [&](int thread, const QString &from, const QString &text) {
        const auto roots = engine->rootObjects();
        auto *window = roots.isEmpty() ? nullptr : qobject_cast<QWindow *>(roots.first());
        if (window && window->isActive() && shownByShell()) {
            return;
        }
        auto msg = QDBusMessage::createMethodCall("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                                                  "org.freedesktop.Notifications", "Notify");
        msg << QStringLiteral("Messages") << uint(0) << QStringLiteral("org.wildos.Messages") << from << text
            << QStringList{"default", QObject::tr("Open")}
            << QVariantMap{{"desktop-entry", QStringLiteral("org.wildos.Messages")}, {"category", QStringLiteral("im.received")},
                           // The shell matches priority conversations on this (D90).
                           {"x-wildos-number", store.number(thread)}}
            << -1;
        QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
    });

    const int rc = app.exec();
    engine.reset();
    return rc;
}

#include "main.moc"
