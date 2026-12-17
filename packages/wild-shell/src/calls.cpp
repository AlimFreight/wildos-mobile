#include "calls.h"

#include "dbusasync.h"

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QSettings>

using namespace DBusAsync;

static const char *MM = "org.freedesktop.ModemManager1";
static const char *MM_PATH = "/org/freedesktop/ModemManager1";
static const char *VOICE = "org.freedesktop.ModemManager1.Modem.Voice";
static const char *CALL = "org.freedesktop.ModemManager1.Call";

// ModemManager's MMCallState.
enum { Dialing = 1, RingingOut = 2, RingingIn = 3, Active = 4, Held = 5, Waiting = 6, Terminated = 7 };

Calls::Calls(QObject *parent)
    : QObject(parent)
{
    auto sys = QDBusConnection::systemBus();
    // Empty paths match every modem and every call.
    sys.connect(MM, QString(), VOICE, "CallAdded", this, SLOT(callAdded(QDBusObjectPath)));
    sys.connect(MM, QString(), VOICE, "CallDeleted", this, SLOT(callDeleted(QDBusObjectPath)));
    sys.connect(MM, QString(), CALL, "StateChanged", this,
                SLOT(stateChanged(int, int, uint, QDBusMessage)));
    sys.connect(MM, MM_PATH, "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", this,
                SLOT(modemsChanged()));
    auto *watch = new QDBusServiceWatcher(MM, sys, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watch, &QDBusServiceWatcher::serviceOwnerChanged, this, &Calls::modemsChanged);
    scan();

    // wild-phone says when it rings too, which covers its demo call (no
    // modem) and a ring it has silenced itself.
    auto session = QDBusConnection::sessionBus();
    session.connect("org.wildos.Phone", "/org/wildos/Phone", "org.wildos.Phone", "RingingChanged", this,
                    SLOT(phoneRingingChanged(bool)));
    auto *phone = new QDBusServiceWatcher("org.wildos.Phone", session, QDBusServiceWatcher::WatchForUnregistration, this);
    connect(phone, &QDBusServiceWatcher::serviceUnregistered, this, [this] { phoneRingingChanged(false); });
}

void Calls::phoneRingingChanged(bool ringing)
{
    if (ringing == m_phoneRinging) {
        return;
    }
    m_phoneRinging = ringing;
    emit changed();
}

bool Calls::active() const
{
    for (int s : m_calls) {
        if (s == Dialing || s == RingingOut || s == Active || s == Held) {
            return true;
        }
    }
    return ringing();
}

bool Calls::ringing() const
{
    if (m_phoneRinging) {
        return true;
    }
    for (int s : m_calls) {
        if (s == RingingIn || s == Waiting) {
            return true;
        }
    }
    return false;
}

void Calls::modemsChanged()
{
    scan();
}

// Calls that were already there when the shell started (or ModemManager
// restarted): every modem's Calls, then each call's state.
void Calls::scan()
{
    auto sys = QDBusConnection::systemBus();
    call(sys, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner",
         {QString(MM)}, this, [this, sys](const QDBusMessage &owned) {
             if (!owned.arguments().value(0).toBool()) {
                 if (!m_calls.isEmpty()) {
                     m_calls.clear();
                     emit changed();
                 }
                 return;
             }
             call(sys, MM, MM_PATH, "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", {}, this,
                  [this](const QDBusMessage &reply) {
                      if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
                          return;
                      }
                      const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
                      arg.beginMap();
                      while (!arg.atEnd()) {
                          QDBusObjectPath modem;
                          QMap<QString, QVariantMap> ifaces;
                          arg.beginMapEntry();
                          arg >> modem >> ifaces;
                          arg.endMapEntry();
                          QList<QDBusObjectPath> calls;
                          const QVariant v = ifaces.value(VOICE).value("Calls");
                          if (v.canConvert<QDBusArgument>()) {
                              v.value<QDBusArgument>() >> calls;
                          }
                          for (const QDBusObjectPath &c : calls) {
                              watchCall(c.path());
                          }
                      }
                      arg.endMap();
                  }, false);
         });
}

void Calls::watchCall(const QString &path)
{
    get(QDBusConnection::systemBus(), MM, path, CALL, "State", this,
        [this, path](const QVariant &state) {
            if (state.isValid()) {
                setState(path, state.toInt());
            }
        });
}

void Calls::callAdded(const QDBusObjectPath &path)
{
    watchCall(path.path());
}

void Calls::callDeleted(const QDBusObjectPath &path)
{
    if (m_calls.remove(path.path())) {
        emit changed();
    }
}

void Calls::hangUp()
{
    for (auto it = m_calls.cbegin(); it != m_calls.cend(); ++it) {
        if (it.value() == Dialing || it.value() == RingingOut || it.value() == Active) {
            QDBusConnection::systemBus().asyncCall(
                QDBusMessage::createMethodCall(MM, it.key(), CALL, QStringLiteral("Hangup")));
        }
    }
}

void Calls::stateChanged(int, int newState, uint, const QDBusMessage &message)
{
    setState(message.path(), newState);
}

void Calls::setState(const QString &path, int state)
{
    const bool wasRinging = ringing();
    if (state == Terminated) {
        m_calls.remove(path);
    } else {
        m_calls.insert(path, state);
    }
    if (!wasRinging && ringing()) {
        get(QDBusConnection::systemBus(), MM, path, CALL, "Number", this, [this](const QVariant &number) {
            if (mayRing(number.toString())) {
                emit incoming();
            }
        });
    }
    emit changed();
}

// The same rule as wild-phone's Calls::mayRing (Settings > Modes): in Do
// not disturb only the allowed callers ring, and anyone calling again
// within 15 minutes when repeat callers are on. Nobody is starred until
// Wild OS has a contacts store with stars.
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
    return modes.value("exceptions/repeatCallers", true).toBool() && last.isValid() && last.secsTo(now) <= 15 * 60;
}
