// Tellygram, a Telegram client for Wild OS, built on TDLib.
//
//   wild-chat [--demo] [--start PAGE] [--preview-chrome]
//   wild-chat --background
//
// --background runs without a window: TDLib stays connected and new messages
// become notifications (docs/decisions.md D89). A window
// opened later takes TDLib over from it through Handover(), since only one
// process may hold TDLib's database.
//
// --demo shows the Conversation board's people and messages from memory and
// never touches the network.

#include "broker.h"
#include "camera.h"
#include "chatlist.h"
#include "demo.h"
#include "gallery.h"
#include "messages.h"
#include "notifier.h"
#include "telegram.h"
#include "theme.h"
#include "voice.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QThread>
#include <QTimer>
#include <QWindow>

#include <memory>

// The name and everything that says it come from wildapp.json at build time
// (CMakeLists.txt), so renaming the app is a change to that file and the icon.
class App : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString name MEMBER name CONSTANT)
    Q_PROPERTY(QString version MEMBER version CONSTANT)
    Q_PROPERTY(QString id MEMBER id CONSTANT)
    Q_PROPERTY(bool demo MEMBER demo CONSTANT)
    Q_PROPERTY(bool previewChrome MEMBER previewChrome CONSTANT)
    Q_PROPERTY(QString startPage MEMBER startPage CONSTANT)
    Q_PROPERTY(QString shareDir MEMBER shareDir NOTIFY shareDirChanged)
    Q_PROPERTY(bool sandboxed READ sandboxed CONSTANT)
public:
    QString name = QStringLiteral(WILD_APP_NAME);
    QString version = QStringLiteral(WILD_APP_VERSION);
    QString id = QStringLiteral(WILD_APP_ID);
    bool demo = false;
    bool previewChrome = false;
    QString startPage;
    QString shareDir;
    bool sandboxed() const { return !qEnvironmentVariableIsEmpty("WILD_APP_ID"); }

    // Links open in the person's browser through the portal: the sandbox has
    // no way to start another app itself.
    Q_INVOKABLE void openUrl(const QString &url)
    {
        QDBusMessage msg = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                                          "org.freedesktop.portal.OpenURI", "OpenURI");
        msg << QString() << url << QVariantMap{};
        QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
    }

    Q_INVOKABLE void shareDone()
    {
        shareDir.clear();
        emit shareDirChanged();
    }

signals:
    void shareDirChanged();
};

// org.wildos.Chat on the session bus, which the sandbox's D-Bus filter lets
// the app own: whoever holds TDLib holds the name.
class Service : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Chat")
public:
    Service(Telegram *tg, QObject *parent)
        : QObject(parent)
        , m_tg(tg)
    {
    }

public slots:
    // Closes TDLib and exits; answers once the database is closed.
    void Handover(const QDBusMessage &msg)
    {
        msg.setDelayedReply(true);
        const QDBusMessage reply = msg.createReply();
        m_tg->close([reply] {
            QDBusConnection::sessionBus().send(reply);
            QDBusConnection::sessionBus().unregisterService(QStringLiteral(WILD_APP_ID));
            QCoreApplication::quit();
        });
    }
    void Show() { emit showRequested(); }

signals:
    void showRequested();

private:
    Telegram *m_tg;
};

// Only one process may hold TDLib's database: the window while it is on
// screen, the background receiver (wild-bg-ID.service, docs/decisions.md
// D89 and D102) the rest of the time. The window takes over when it comes
// to the front and, a few seconds after it leaves, closes TDLib, lets go of
// the bus name and asks the platform to start the receiver again; a window
// frozen in the background would otherwise hold the database and leave the
// receiver unable to start.
class Lease : public QObject
{
public:
    explicit Lease(Telegram *tg)
        : m_tg(tg)
    {
        m_away.setSingleShot(true);
        m_away.setInterval(3000);
        connect(&m_away, &QTimer::timeout, this, [this] { release({}); });
    }

    void acquire()
    {
        if (m_holding || m_releasing) return;
        auto bus = QDBusConnection::sessionBus();
        if (bus.isConnected() && bus.interface()) {
            if (bus.interface()->isServiceRegistered(QStringLiteral(WILD_APP_ID))) {
                QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral(WILD_APP_ID), "/", "org.wildos.Chat", "Handover");
                bus.call(msg, QDBus::Block, 15000);
                for (int i = 0; i < 50 && bus.interface()->isServiceRegistered(QStringLiteral(WILD_APP_ID)); i++) QThread::msleep(100);
            }
            bus.registerService(QStringLiteral(WILD_APP_ID));
        }
        m_holding = true;
        m_tg->start();
    }

    void release(std::function<void()> done)
    {
        if (!m_holding || m_releasing) {
            if (done) done();
            return;
        }
        m_releasing = true;
        m_tg->close([this, done] {
            QDBusConnection::sessionBus().unregisterService(QStringLiteral(WILD_APP_ID));
            m_holding = false;
            m_releasing = false;
            if (Broker::available()) {
                Broker::call(this, {{"op", "background"}}, [done](const QJsonObject &r, int) {
                    qInfo("chat: handed back to the background receiver: %s", r.value("ok").toBool() ? "running" : "not running");
                    if (done) done();
                });
            } else if (done) {
                done();
            }
        });
    }

    void stateChanged(Qt::ApplicationState s)
    {
        if (s == Qt::ApplicationActive) {
            m_away.stop();
            acquire();
        } else if (m_holding) {
            m_away.start();
        }
    }

private:
    Telegram *m_tg;
    QTimer m_away;
    bool m_holding = false;
    bool m_releasing = false;
};

int main(int argc, char *argv[])
{
    const bool background = argc > 1 && QByteArray(argv[1]) == "--background";
    std::unique_ptr<QCoreApplication> app(background ? new QCoreApplication(argc, argv) : new QGuiApplication(argc, argv));
    QCoreApplication::setApplicationName(QStringLiteral(WILD_APP_NAME));
    QCoreApplication::setApplicationVersion(QStringLiteral(WILD_APP_VERSION));
    QCoreApplication::setOrganizationName(QString());
    if (!background) QGuiApplication::setDesktopFileName(QStringLiteral(WILD_APP_ID));

    QCommandLineParser parser;
    parser.addOption({"background", "Stay connected without a window and show new messages as notifications."});
    parser.addOption({"demo", "Show sample chats from memory. Nothing is sent."});
    parser.addOption({"start", "Open PAGE first (chats, conversation, archive, sign-in), for screenshots.", "page"});
    parser.addOption({"share", "Send what another app shared, from DIR (the platform passes it).", "dir"});
    parser.addOption({"preview-chrome", "Draw the boards' status row, for screenshots outside the shell."});
    parser.addVersionOption();
    parser.addHelpOption();
    parser.process(*app);

    App info;
    info.demo = parser.isSet("demo");
    info.previewChrome = parser.isSet("preview-chrome");
    info.startPage = parser.value("start");
    info.shareDir = parser.value("share");

    Telegram tg(info.demo);
    Notifier notifier(&tg);
    Service service(&tg, nullptr);
    auto bus = QDBusConnection::sessionBus();
    Lease lease(&tg);
    if (!info.demo && bus.isConnected()) {
        if (background && !bus.registerService(QStringLiteral(WILD_APP_ID))) return 0;
        bus.registerObject("/", &service, QDBusConnection::ExportAllSlots);
    }
    if (info.demo) {
        loadDemo(&tg);
        if (info.startPage == u"notification") QTimer::singleShot(4000, &tg, [&tg] { demoNotification(&tg); });
    } else if (background) {
        tg.start();
    } else {
        lease.acquire();
    }

    if (background) {
        qInfo("chat: running in the background, %s", info.demo ? "demo" : tg.configured() ? "connecting" : "not configured, nothing to do");
        // A demo receiver stays up without TDLib, to measure what the
        // process costs on its own.
        if (!tg.configured() && !info.demo) return 0;
        return app->exec();
    }

    ChatListModel::setTelegram(&tg);
    MessageModel::setTelegram(&tg);
    qmlRegisterSingletonInstance("WildChat.Backend", 1, 0, "App", &info);
    qmlRegisterSingletonInstance("WildChat.Backend", 1, 0, "Telegram", &tg);
    Gallery gallery;
    ThemeMode theme;
    qmlRegisterSingletonInstance("WildChat.Backend", 1, 0, "ThemeMode", &theme);
    qmlRegisterSingletonInstance("WildChat.Backend", 1, 0, "Gallery", &gallery);
    qmlRegisterType<ChatListModel>("WildChat.Backend", 1, 0, "ChatListModel");
    qmlRegisterType<MessageModel>("WildChat.Backend", 1, 0, "MessageModel");
    qmlRegisterType<VoiceRecorder>("WildChat.Backend", 1, 0, "VoiceRecorder");
    qmlRegisterType<Camera>("WildChat.Backend", 1, 0, "Camera");

    // TDLib's database must be closed before the process ends.
    QGuiApplication::setQuitOnLastWindowClosed(false);
    auto *gui = static_cast<QGuiApplication *>(app.get());
    QObject::connect(gui, &QGuiApplication::lastWindowClosed, &tg, [&tg, &lease, &info] {
        if (info.demo) tg.close([] { QCoreApplication::quit(); });
        else lease.release([] { QCoreApplication::quit(); });
    });
    if (!info.demo) QObject::connect(gui, &QGuiApplication::applicationStateChanged, &lease, [&lease](Qt::ApplicationState s) { lease.stateChanged(s); });

    auto engine = std::make_unique<QQmlApplicationEngine>();
    QObject::connect(engine.get(), &QQmlApplicationEngine::objectCreationFailed, app.get(),
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine->loadFromModule("WildChat", "Main");
    if (engine->rootObjects().isEmpty()) return 1;
    auto *window = qobject_cast<QWindow *>(engine->rootObjects().first());
    if (window) {
        QObject::connect(window, &QWindow::activeChanged, &notifier, [window, &notifier] { notifier.setActive(window->isActive()); });
        QObject::connect(&service, &Service::showRequested, window, [window] {
            window->show();
            window->requestActivate();
        });
    }
    QObject::connect(&notifier, &Notifier::openChat, engine.get(), [&engine, window](qint64 chatId) {
        QMetaObject::invokeMethod(engine->rootObjects().first(), "openChat", Q_ARG(QVariant, QVariant::fromValue(chatId)));
        if (window) window->requestActivate();
    });
    // For comparing with the boards off the phone: WILD_CHAT_GRAB=file.png
    // saves the window after it settles and quits.
    if (const QString grab = qEnvironmentVariable("WILD_CHAT_GRAB"); !grab.isEmpty() && window) {
        QTimer::singleShot(qEnvironmentVariableIntValue("WILD_CHAT_GRAB_MS") > 0 ? qEnvironmentVariableIntValue("WILD_CHAT_GRAB_MS") : 3000, window, [window, grab] {
            if (auto *q = qobject_cast<QQuickWindow *>(window)) q->grabWindow().save(grab);
            QCoreApplication::exit(0);
        });
    }
    const int rc = app->exec();
    engine.reset();
    return rc;
}

#include "main.moc"
