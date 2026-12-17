// Wild OS Contacts: the people in the phone's contacts store (wild-pim).
//
//   wild-contacts [--new NUMBER] [--contact ID] [--accounts] [--me] [FILE.vcf]
//
// --new opens a new contact with that number filled in (Phone and Messages
// use it for "Add to contacts"); --contact opens one contact; --accounts
// opens the sync accounts; --me opens your own card and the emergency
// information; a .vcf file is offered for import. A second launch hands
// its request to the running copy over D-Bus.

#include "pim.h"
#include "platform.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>
#include <QWindow>

#include <memory>

static const char *kService = "org.wildos.Contacts";

// org.wildos.Contacts on the session bus: Open(what, value), where what is
// new, contact, accounts, me, import or show.
class Launcher : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Contacts")
    Q_PROPERTY(QString startWhat MEMBER startWhat CONSTANT)
    Q_PROPERTY(QString startValue MEMBER startValue CONSTANT)
public:
    using QObject::QObject;
    QString startWhat;
    QString startValue;

public slots:
    void Open(const QString &what, const QString &value) { emit openRequested(what, value); }

signals:
    void openRequested(const QString &what, const QString &value);
};

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("wildos");
    app.setApplicationName("contacts");
    app.setApplicationDisplayName(QObject::tr("Contacts"));
    app.setDesktopFileName("org.wildos.Contacts");

    QCommandLineParser parser;
    parser.addOption({"new", "Add a contact with NUMBER.", "number"});
    parser.addOption({"contact", "Open the contact with ID.", "id"});
    parser.addOption({"accounts", "Open the sync accounts."});
    parser.addOption({"me", "Open your own card and emergency information."});
    parser.addPositionalArgument("file", "A .vcf file to import.");
    parser.addHelpOption();
    parser.process(app);

    QString what = QStringLiteral("show"), value;
    if (parser.isSet("new")) {
        what = "new";
        value = parser.value("new");
    } else if (parser.isSet("contact")) {
        what = "contact";
        value = parser.value("contact");
    } else if (parser.isSet("accounts")) {
        what = "accounts";
    } else if (parser.isSet("me")) {
        what = "me";
    } else if (!parser.positionalArguments().isEmpty()) {
        what = "import";
        value = parser.positionalArguments().first();
        if (value.startsWith(QLatin1String("file:"))) {
            value = QUrl(value).toLocalFile();
        }
    }

    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && !bus.registerService(kService)) {
        QDBusMessage msg = QDBusMessage::createMethodCall(kService, "/org/wildos/Contacts", kService, "Open");
        msg << what << value;
        bus.call(msg);
        return 0;
    }

    Platform platform(false);
    Pim pim;
    Launcher launcher;
    launcher.startWhat = what;
    launcher.startValue = value;
    bus.registerObject("/org/wildos/Contacts", &launcher, QDBusConnection::ExportAllSlots);

    qmlRegisterSingletonInstance("WildContacts.Backend", 1, 0, "Platform", &platform);
    qmlRegisterSingletonInstance("WildContacts.Backend", 1, 0, "Pim", &pim);
    qmlRegisterSingletonInstance("WildContacts.Backend", 1, 0, "Launcher", &launcher);

    // Deleted before the application, or Qt Quick's image threads hang exit.
    auto engine = std::make_unique<QQmlApplicationEngine>();
    QObject::connect(engine.get(), &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine->loadFromModule("WildContacts", "Main");
    Platform::grabIfAsked(*engine);
    const int rc = app.exec();
    engine.reset();
    return rc;
}

#include "main.moc"
