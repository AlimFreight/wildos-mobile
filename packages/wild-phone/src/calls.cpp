#include "calls.h"
#include "aml.h"

#include <QProcess>
#include <QStandardPaths>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QSettings>

static const char *kCallIface = "org.freedesktop.ModemManager1.Call";

// MMCallState
enum { CallUnknown = 0, CallDialing, CallRingingOut, CallRingingIn, CallActive, CallHeld, CallWaiting, CallTerminated };

static QDBusMessage mmCall(const QString &path, const QString &iface, const QString &method)
{
    return QDBusMessage::createMethodCall(Modem::Service, path, iface, method);
}

// callaudiod routes call audio (earpiece or speaker) and mutes the mic.
static void callAudio(const QString &method, const QVariant &arg)
{
    auto msg = QDBusMessage::createMethodCall("org.mobian_project.CallAudio", "/org/mobian_project/CallAudio",
                                              "org.mobian_project.CallAudio", method);
    msg << arg;
    QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
}

Calls::Calls(Modem *modem, bool demo, QObject *parent)
    : QObject(parent)
    , m_modem(modem)
    , m_demo(demo)
{
    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, &Calls::secondsChanged);
    // The Calls volume moved in Settings during a call takes effect at once.
    m_styleWatch.addPath(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/wildos");
    connect(&m_styleWatch, &QFileSystemWatcher::directoryChanged, this, &Calls::applyCallVolume);
    m_endLinger.setSingleShot(true);
    m_endLinger.setInterval(1500);
    connect(&m_endLinger, &QTimer::timeout, this, [this] {
        m_callPath.clear();
        setState({});
        onCallAdded();
    });
    connect(m_modem, &Modem::modemChanged, this, &Calls::watchVoice);
    if (m_demo) {
        // Demo mode: the call drawn on the InCall board, two minutes in.
        m_name = "Sam";
        m_label = tr("Mobile");
        m_number = "07700 900456";
        m_secondsBase = 134;
        m_speaker = true;
        // WILD_APP_STATE=incoming rings instead, for the lock screen test
        // (tests/emu/calls.py): Answer starts the call, Decline ends it.
        if (qEnvironmentVariable("WILD_APP_STATE") == QLatin1String("incoming")) {
            m_secondsBase = 0;
            m_state = "incoming";
            return;
        }
        m_clock.start();
        m_state = "active";
        m_tick.start();
        return;
    }
    watchVoice();
}

int Calls::seconds() const
{
    return m_clock.isValid() ? m_secondsBase + int(m_clock.elapsed() / 1000) : 0;
}

void Calls::watchVoice()
{
    auto bus = QDBusConnection::systemBus();
    if (!m_voicePath.isEmpty()) {
        bus.disconnect(Modem::Service, m_voicePath, Modem::VoiceIface, "CallAdded", this, SLOT(onCallAdded()));
        bus.disconnect(Modem::Service, m_voicePath, Modem::VoiceIface, "CallDeleted", this, SLOT(onCallAdded()));
    }
    m_voicePath = m_modem->path();
    if (!m_voicePath.isEmpty()) {
        bus.connect(Modem::Service, m_voicePath, Modem::VoiceIface, "CallAdded", this, SLOT(onCallAdded()));
        bus.connect(Modem::Service, m_voicePath, Modem::VoiceIface, "CallDeleted", this, SLOT(onCallAdded()));
    }
    onCallAdded();
}

void Calls::onCallAdded()
{
    if (m_demo || m_voicePath.isEmpty()) {
        return;
    }
    const QDBusReply<QList<QDBusObjectPath>> reply =
        QDBusConnection::systemBus().call(mmCall(m_voicePath, Modem::VoiceIface, "ListCalls"), QDBus::Block, 3000);
    if (!reply.isValid()) {
        return;
    }
    // Keep the call on screen while it lasts; otherwise take the first live one.
    QString pick;
    for (const QDBusObjectPath &p : reply.value()) {
        if (p.path() == m_callPath) {
            return;
        }
        const int st = Modem::properties(p.path(), kCallIface).value("State").toInt();
        if (pick.isEmpty() && st != CallTerminated) {
            pick = p.path();
        }
    }
    if (!pick.isEmpty() && !m_endLinger.isActive()) {
        track(pick);
    }
}

void Calls::track(const QString &callPath)
{
    auto bus = QDBusConnection::systemBus();
    if (!m_callPath.isEmpty()) {
        bus.disconnect(Modem::Service, m_callPath, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                       this, SLOT(onCallChanged()));
    }
    m_callPath = callPath;
    m_clock.invalidate();
    m_secondsBase = 0;
    m_muted = m_speaker = false;
    emit audioChanged();
    bus.connect(Modem::Service, m_callPath, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                this, SLOT(onCallChanged()));
    readCall();
}

void Calls::onCallChanged()
{
    readCall();
}

void Calls::readCall()
{
    if (m_callPath.isEmpty()) {
        return;
    }
    const QVariantMap p = Modem::properties(m_callPath, kCallIface);
    if (p.isEmpty()) {
        setState("ended");
        return;
    }
    m_number = p.value("Number").toString();
    // Without a contacts store the number is the name.
    m_name = m_number;
    m_label.clear();
    switch (p.value("State").toInt()) {
    case CallDialing: setState("dialing"); break;
    case CallRingingOut: setState("ringing"); break;
    case CallRingingIn: case CallWaiting: setState("incoming"); break;
    case CallActive: setState("active"); break;
    case CallHeld: setState("held"); break;
    case CallTerminated: setState("ended"); break;
    default: setState("dialing"); break;
    }
}

void Calls::setState(const QString &s)
{
    if (s == m_state) {
        emit changed();
        return;
    }
    const QString was = m_state;
    m_state = s;
    if (s == "incoming") {
        m_silenced = !mayRing(m_number);
        if (!m_silenced) {
            ring(true);
            emit showRequested();
        }
    } else {
        ring(false);
        if (s != "ended") {
            m_silenced = false;
        }
    }
    if (s == "dialing" || (s == "incoming" && !m_silenced)) {
        startAudio(true);
    }
    if (s == "active" && !m_clock.isValid()) {
        m_clock.start();
        m_tick.start();
        // After callaudiod has moved the audio to the call's route.
        QTimer::singleShot(600, this, &Calls::applyCallVolume);
    }
    if (s == "ended" || s.isEmpty()) {
        m_tick.stop();
        if (!was.isEmpty() && was != "ended") {
            startAudio(false);
        }
        if (s == "ended") {
            m_endLinger.start();
        }
    }
    emit changed();
    emit secondsChanged();
}

void Calls::startAudio(bool on)
{
    if (m_demo) return;
    callAudio("SelectMode", QVariant::fromValue(uint(on ? 1 : 0)));
    if (!on) {
        callAudio("EnableSpeaker", false);
        callAudio("MuteMic", false);
    }
}

void Calls::ring(bool on)
{
    auto bus = QDBusConnection::sessionBus();
    if (on && m_ringId == 0) {
        auto msg = QDBusMessage::createMethodCall("org.sigxcpu.Feedback", "/org/sigxcpu/Feedback",
                                                  "org.sigxcpu.Feedback", "TriggerFeedback");
        msg << QStringLiteral("org.wildos.Phone") << QStringLiteral("phone-incoming-call")
            << QVariantMap() << -1;
        const QDBusReply<uint> reply = bus.call(msg, QDBus::Block, 2000);
        if (reply.isValid()) m_ringId = reply.value();
    } else if (!on && m_ringId != 0) {
        auto msg = QDBusMessage::createMethodCall("org.sigxcpu.Feedback", "/org/sigxcpu/Feedback",
                                                  "org.sigxcpu.Feedback", "EndFeedback");
        msg << m_ringId;
        bus.call(msg, QDBus::NoBlock);
        m_ringId = 0;
    }
}

void Calls::dial(const QString &number)
{
    const QString n = number.trimmed();
    if (n.isEmpty()) return;
    if (m_demo) {
        m_name = n;
        m_number = n;
        m_label.clear();
        m_clock.invalidate();
        m_secondsBase = 0;
        setState("dialing");
        QTimer::singleShot(2000, this, [this] { if (m_state == "dialing") setState("active"); });
        emit showRequested();
        return;
    }
    if (!m_modem->ready()) {
        emit failed(m_modem->status());
        return;
    }
    auto msg = mmCall(m_voicePath, Modem::VoiceIface, "CreateCall");
    msg << QVariantMap{{"number", n}};
    const QDBusReply<QDBusObjectPath> reply = QDBusConnection::systemBus().call(msg, QDBus::Block, 10000);
    if (!reply.isValid()) {
        emit failed(tr("The call could not be started"));
        return;
    }
    if (m_location) {
        m_location->callPlaced(n);
    }
    track(reply.value().path());
    QDBusConnection::systemBus().call(mmCall(m_callPath, kCallIface, "Start"), QDBus::NoBlock);
    emit showRequested();
}

void Calls::accept()
{
    ring(false);
    if (m_demo) { setState("active"); return; }
    if (!m_callPath.isEmpty())
        QDBusConnection::systemBus().call(mmCall(m_callPath, kCallIface, "Accept"), QDBus::NoBlock);
}

void Calls::hangup()
{
    ring(false);
    if (m_demo) { setState("ended"); return; }
    if (m_callPath.isEmpty()) return;
    QDBusConnection::systemBus().call(mmCall(m_callPath, kCallIface, "Hangup"), QDBus::NoBlock);
}

void Calls::silenceRinging()
{
    ring(false);
}

void Calls::sendTone(const QString &key)
{
    if (m_demo || m_callPath.isEmpty() || m_state != "active") return;
    auto msg = mmCall(m_callPath, kCallIface, "SendDtmf");
    msg << key;
    QDBusConnection::systemBus().call(msg, QDBus::NoBlock);
}

void Calls::setMuted(bool on)
{
    m_muted = on;
    if (!m_demo) callAudio("MuteMic", on);
    emit audioChanged();
}

void Calls::setSpeaker(bool on)
{
    m_speaker = on;
    if (!m_demo) callAudio("EnableSpeaker", on);
    emit audioChanged();
}

// Do not disturb's exceptions for calls (Settings > Modes, modes.conf): who
// still rings, and whether someone calling again within 15 minutes does.
// Every incoming call counts towards the repeat, rung or not.
bool Calls::mayRing(const QString &number)
{
    QString key;
    for (const QChar c : number) {
        if (c.isDigit()) {
            key += c;
        }
    }
    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime last = m_lastCallFrom.value(key);
    if (!key.isEmpty()) {
        m_lastCallFrom.insert(key, now);
    }
    if (!QSettings("wildos", "shell").value("doNotDisturb", false).toBool()) {
        return true;
    }
    QSettings modes("wildos", "modes");
    const QString who = modes.value("exceptions/calls", "everyone").toString();
    if (who == QLatin1String("everyone")) {
        return true;
    }
    if (modes.value("exceptions/repeatCallers", true).toBool() && last.isValid() && last.secsTo(now) <= 15 * 60) {
        return true;
    }
    // "starred" needs a contacts store with stars, which Wild OS does not
    // have yet, so nobody is starred and only repeat callers get through.
    return false;
}

// Settings > Sound > Calls (sounds/callVolume in style.conf): the volume of
// whatever plays the call, set as it connects and again whenever it changes
// during the call.
void Calls::applyCallVolume()
{
    if (m_demo || m_state != u"active") {
        return;
    }
    const int volume = qBound(5, QSettings("wildos", "style").value("sounds/callVolume", 70).toInt(), 100);
    QProcess::startDetached("wpctl", {"set-volume", "@DEFAULT_AUDIO_SINK@", QString::number(volume) + "%"});
}
