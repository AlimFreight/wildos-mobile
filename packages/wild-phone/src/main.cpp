// Wild OS Phone: the dialer and the in-call screen.
//
//   wild-phone [--daemon] [--demo] [--emergency [--sos]] [tel:NUMBER]
//
// --daemon starts without a window and waits for calls (the session starts
// it this way so incoming calls ring). Opening Phone again shows the window
// of the running copy. --demo shows the call drawn on the InCall board, with
// no modem involved and nothing dialled; it is for screenshots only.
// --emergency shows the emergency dialer (the power menu's Emergency, also
// over the lock screen): 112 ready to call, emergency numbers only, and
// leaving it hides the window. With --sos (five presses of the power
// button, Settings > Safety > Emergency SOS) it counts down five seconds,
// with an alarm if chosen, then calls, and texts the emergency contacts
// where the phone is if chosen.

#include "calls.h"
#include "aml.h"
#include "modem.h"
#include "platform.h"
#include "voicelevel.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QFileInfo>
#include <QProcess>
#include <QThread>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QSettings>
#include <QUrl>

#include <memory>

static const char *kService = "org.wildos.Phone";

// org.wildos.Phone on the session bus: Show(number) brings the window up,
// with the number in the dialer if one is given; ShowEmergency() brings up
// the emergency dialer. For the shell's buttons (behaviour spec, Hardware
// buttons): SilenceRinging() and Decline() for the power and volume keys
// during an incoming call, and RingingChanged(ringing) so it knows when.
class Launcher : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Phone")
    Q_PROPERTY(bool daemon MEMBER daemon CONSTANT)
    Q_PROPERTY(QString initialNumber MEMBER initialNumber CONSTANT)
    Q_PROPERTY(bool emergency MEMBER emergency NOTIFY emergencyChanged)
    Q_PROPERTY(bool sos MEMBER sos NOTIFY emergencyChanged)
public:
    using QObject::QObject;
    bool daemon = false;
    QString initialNumber;
    bool emergency = false;
    bool sos = false;
    Calls *calls = nullptr;
    Modem *modem = nullptr;

    // Settings > Safety > Emergency SOS (shell.conf sos/...).
    Q_INVOKABLE QVariantMap sosSettings() const
    {
        QSettings s("wildos", "shell");
        return {{"alarm", s.value("sos/alarm", true).toBool()},
                {"location", s.value("sos/location", true).toBool()},
                {"number", s.value("sos/number", "112").toString()}};
    }

    // Texts every emergency contact (emergency.conf) through the modem.
    // Returns how many were sent off.
    Q_INVOKABLE int textEmergencyContacts(const QString &text)
    {
        if (!modem || !modem->ready()) {
            return 0;
        }
        int sent = 0;
        QSettings e("wildos", "emergency");
        for (const QString &entry : e.value("contacts").toStringList()) {
            const QString number = entry.section(QLatin1Char('|'), 1).trimmed();
            if (number.isEmpty()) {
                continue;
            }
            auto bus = QDBusConnection::systemBus();
            auto create = QDBusMessage::createMethodCall(Modem::Service, modem->path(), Modem::MessagingIface, "Create");
            create << QVariantMap{{"number", number}, {"text", text}};
            const QDBusMessage reply = bus.call(create, QDBus::Block, 10000);
            if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
                qWarning("wild-phone: SOS text to an emergency contact could not be made");
                continue;
            }
            const QString sms = qvariant_cast<QDBusObjectPath>(reply.arguments().first()).path();
            bus.asyncCall(QDBusMessage::createMethodCall(Modem::Service, sms, "org.freedesktop.ModemManager1.Sms", "Send"));
            ++sent;
        }
        return sent;
    }

    // Whether any app may use the microphone (the quick controls chip).
    Q_INVOKABLE bool appsCanUseMicrophone() const
    {
        return QSettings("wildos", "shell").value("privacy/microphone", true).toBool();
    }

    // Settings > Safety and emergency (emergency.conf): the contacts and
    // medical details the emergency dialer may show without an unlock.
    // Empty when the owner chose not to show them on the lock screen.
    Q_INVOKABLE QVariantMap emergencyInfo() const
    {
        QSettings s("wildos", "emergency");
        if (!s.value("showOnLockScreen", true).toBool()) {
            return {};
        }
        QVariantList contacts;
        for (const QString &entry : s.value("contacts").toStringList()) {
            const QString name = entry.section(QLatin1Char('|'), 0, 0).trimmed();
            const QString number = entry.section(QLatin1Char('|'), 1).trimmed();
            if (!number.isEmpty()) {
                contacts.append(QVariantMap{{"name", name.isEmpty() ? number : name}, {"number", number}});
            }
        }
        // Label and value, in the order Settings asks for them; only what
        // was filled in.
        static const QList<QPair<const char *, const char *>> fields = {
            {"medical/name", QT_TR_NOOP("Name")},
            {"medical/bloodType", QT_TR_NOOP("Blood type")},
            {"medical/allergies", QT_TR_NOOP("Allergies")},
            {"medical/medications", QT_TR_NOOP("Medications")},
            {"medical/conditions", QT_TR_NOOP("Conditions")},
            {"medical/notes", QT_TR_NOOP("Notes")},
        };
        QVariantList medical;
        for (const auto &f : fields) {
            const QString value = s.value(f.first).toString().trimmed();
            if (!value.isEmpty()) {
                medical.append(QVariantMap{{"label", tr(f.second)}, {"value", value}});
            }
        }
        if (s.value("medical/organDonor", false).toBool()) {
            medical.append(QVariantMap{{"label", tr("Organ donor")}, {"value", tr("Yes")}});
        }
        if (contacts.isEmpty() && medical.isEmpty()) {
            return {};
        }
        return {{"contacts", contacts}, {"medical", medical}};
    }

public slots:
    void Show(const QString &number) { emit showRequested(number); }
    void ShowEmergency()
    {
        emergency = true;
        emit emergencyChanged();
    }
    void ShowSos()
    {
        emergency = true;
        sos = true;
        emit emergencyChanged();
    }
    void SilenceRinging()
    {
        if (calls) calls->silenceRinging();
    }
    void Decline()
    {
        if (calls && calls->state() == QLatin1String("incoming")) calls->hangup();
    }

    // For the phone link agent (wild-link): the paired computer rings with
    // the phone and answers, hangs up, mutes and dials through it. state
    // is Calls' ("" for none, dialing, ringing, incoming, active, held,
    // ended).
    QString CallState(QString &number, QString &name)
    {
        number = calls ? calls->number() : QString();
        name = calls ? calls->name() : QString();
        return calls ? calls->state() : QString();
    }
    void Answer()
    {
        if (calls && calls->state() == QLatin1String("incoming")) calls->accept();
    }
    void HangUp()
    {
        if (calls && calls->inCall()) calls->hangup();
    }
    void SetMuted(bool on)
    {
        if (calls && calls->inCall()) calls->setMuted(on);
    }
    void Dial(const QString &number)
    {
        if (calls && !calls->inCall() && !number.trimmed().isEmpty()) calls->dial(number.trimmed());
    }

signals:
    Q_SCRIPTABLE void RingingChanged(bool ringing);
    Q_SCRIPTABLE void CallChanged(const QString &state, const QString &number, const QString &name);
    void showRequested(const QString &number);
    void emergencyChanged();
};

static QString numberFrom(const QString &arg)
{
    QString n = arg.startsWith("tel:") ? QUrl::fromPercentEncoding(arg.mid(4).toUtf8()) : arg;
    return n.remove(' ');
}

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

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("wildos");
    app.setApplicationName("phone");
    app.setApplicationDisplayName(QObject::tr("Phone"));
    app.setDesktopFileName("org.wildos.Phone");

    QCommandLineParser parser;
    parser.addOption({"daemon", "Start without a window and wait for calls."});
    parser.addOption({"emergency", "Show the emergency dialer, which calls emergency numbers only."});
    parser.addOption({"sos", "With --emergency: count down, then call emergency services (Emergency SOS)."});
    parser.addOption({"demo", "Show the InCall board's call, for screenshots. Dials nothing."});
    parser.addPositionalArgument("number", "Number to put in the dialer (tel: links too).");
    parser.addHelpOption();
    parser.process(app);
    const QString number = numberFrom(parser.positionalArguments().value(0));
    const bool demo = parser.isSet("demo");

    auto bus = QDBusConnection::sessionBus();
    if (!demo && !parser.isSet("daemon") && bus.isConnected()) {
        ensureReceiver(bus, kService);
    }
    if (!demo && bus.isConnected() && !bus.registerService(kService)) {
        if (parser.isSet("daemon")) {
            return 0;
        }
        auto msg = parser.isSet("emergency")
            ? QDBusMessage::createMethodCall(kService, "/org/wildos/Phone", kService, parser.isSet("sos") ? "ShowSos" : "ShowEmergency")
            : QDBusMessage::createMethodCall(kService, "/org/wildos/Phone", kService, "Show");
        if (!parser.isSet("emergency")) {
            msg << number;
        }
        bus.call(msg);
        return 0;
    }
    if (demo) {
        qInfo("wild-phone: demo mode, showing sample call data; no modem is used");
    }

    Platform platform(demo);
    Modem modem;
    Calls calls(&modem, demo);
    EmergencyLocation emergencyLocation(&modem);
    calls.setEmergencyLocation(&emergencyLocation);
    VoiceLevel voice(demo);
    Launcher launcher;
    launcher.daemon = parser.isSet("daemon");
    launcher.initialNumber = number;
    launcher.emergency = parser.isSet("emergency");
    launcher.sos = launcher.emergency && parser.isSet("sos");
    launcher.modem = &modem;
    if (!demo) {
        bus.registerObject("/org/wildos/Phone", &launcher,
                           QDBusConnection::ExportAllSlots | QDBusConnection::ExportScriptableSignals);
    }
    launcher.calls = &calls;
    auto ringing = std::make_shared<bool>(false);
    QObject::connect(&calls, &Calls::changed, &launcher, [&launcher, &calls, ringing] {
        emit launcher.CallChanged(calls.state(), calls.number(), calls.name());
        const bool now = calls.state() == QLatin1String("incoming");
        if (now != *ringing) {
            *ringing = now;
            emit launcher.RingingChanged(now);
        }
    });
    // In daemon mode closing the window only hides it; calls still ring.
    app.setQuitOnLastWindowClosed(!launcher.daemon);

    qmlRegisterSingletonInstance("WildPhone.Backend", 1, 0, "Platform", &platform);
    qmlRegisterSingletonInstance("WildPhone.Backend", 1, 0, "Modem", &modem);
    qmlRegisterSingletonInstance("WildPhone.Backend", 1, 0, "Calls", &calls);
    qmlRegisterSingletonInstance("WildPhone.Backend", 1, 0, "Voice", &voice);
    qmlRegisterSingletonInstance("WildPhone.Backend", 1, 0, "Launcher", &launcher);

    // Deleted before the application, or Qt Quick's image threads hang exit.
    auto engine = std::make_unique<QQmlApplicationEngine>();
    QObject::connect(engine.get(), &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine->loadFromModule("WildPhone", "Main");
    Platform::grabIfAsked(*engine);

    const int rc = app.exec();
    engine.reset();
    return rc;
}

#include "main.moc"
