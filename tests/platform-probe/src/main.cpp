// A test app for platform level 2 (docs/platform.md). Not published.
//
//   platform-probe                the window: file picker buttons, what was shared in
//   platform-probe --background   the receiver: no window, a heartbeat line a minute
//                                 in ~/heartbeat.log, hands over to the window
//   platform-probe --share DIR    the window, showing what was shared into DIR
//
// The receiver owns the app id on the session bus (the D-Bus filter lets an
// app own its id) and answers Handover() by exiting, as Zignal and
// Tellygram do; the window calls it first, then owns the name itself.

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QThread>
#include <QTimer>
#include <QUrl>

static const char *kId = "org.wildos.PlatformProbe";

class Receiver : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.PlatformProbe")
public Q_SLOTS:
    Q_SCRIPTABLE void Handover()
    {
        log("handover");
        QTimer::singleShot(0, qApp, [] { QCoreApplication::exit(0); });
    }
public:
    static void log(const QString &what)
    {
        QFile f(QDir::home().filePath("heartbeat.log"));
        if (f.open(QIODevice::Append)) {
            f.write(QString("%1 %2\n").arg(QDateTime::currentDateTime().toString(Qt::ISODate), what).toUtf8());
        }
    }
};

class Probe : public QObject
{
    Q_OBJECT
public:
    Q_INVOKABLE QString read(const QString &url) const
    {
        QFile f(QUrl(url).toLocalFile());
        if (!f.open(QIODevice::ReadOnly)) {
            return QStringLiteral("cannot open: %1").arg(f.errorString());
        }
        const QByteArray head = f.read(64);
        return QStringLiteral("opened, %1 bytes, starts %2").arg(f.size()).arg(QString::fromUtf8(head.left(24).toHex()));
    }
    Q_INVOKABLE QString list(const QString &url) const
    {
        const QDir d(QUrl(url).toLocalFile());
        return d.entryList(QDir::AllEntries | QDir::NoDotAndDotDot).join(", ");
    }
    Q_INVOKABLE QString write(const QString &url) const
    {
        QFile f(QUrl(url).toLocalFile());
        if (!f.open(QIODevice::WriteOnly)) {
            return QStringLiteral("cannot write: %1").arg(f.errorString());
        }
        f.write("written by the platform probe\n");
        return QStringLiteral("wrote 30 bytes");
    }
    Q_INVOKABLE QString home() const { return QDir::home().entryList(QDir::AllEntries | QDir::NoDotAndDotDot).join(", "); }
};

int main(int argc, char *argv[])
{
    const QStringList args = [&] {
        QStringList a;
        for (int i = 1; i < argc; i++) {
            a << QString::fromLocal8Bit(argv[i]);
        }
        return a;
    }();

    if (args.contains("--background")) {
        QCoreApplication app(argc, argv);
        auto bus = QDBusConnection::sessionBus();
        Receiver receiver;
        bus.registerObject("/", &receiver, QDBusConnection::ExportScriptableSlots);
        if (!bus.registerService(kId)) {
            return 0; // the window has it
        }
        Receiver::log("receiver started");
        QTimer beat;
        QObject::connect(&beat, &QTimer::timeout, [] { Receiver::log("alive"); });
        beat.start(60 * 1000);
        return app.exec();
    }

    QGuiApplication app(argc, argv);
    app.setDesktopFileName(kId);
    auto bus = QDBusConnection::sessionBus();
    if (bus.interface()->isServiceRegistered(kId)) {
        bus.call(QDBusMessage::createMethodCall(kId, "/", kId, "Handover"), QDBus::Block, 3000);
        for (int i = 0; i < 30 && bus.interface()->isServiceRegistered(kId); i++) {
            QThread::msleep(100);
        }
    }
    const bool owned = bus.registerService(kId);
    Receiver::log(owned ? "window owns the name" : "window could not own the name");

    Probe probe;
    QQmlApplicationEngine engine;
    const int s = args.indexOf("--share");
    engine.rootContext()->setContextProperty("probe", &probe);
    engine.rootContext()->setContextProperty("shareDir", s >= 0 ? args.value(s + 1) : QString());
    engine.loadFromModule("PlatformProbe", "Main");
    return app.exec();
}

#include "main.moc"
