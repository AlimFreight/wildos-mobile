#include "geoclueagent.h"

#include "dbusasync.h"
#include "system.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcGeoAgent, "wild.shell.location")

static const char *Service = "org.freedesktop.GeoClue2";
static const char *AgentPath = "/org/freedesktop/GeoClue2/Agent";
// GClueAccuracyLevel: none 0, exact 8.
static constexpr uint LevelNone = 0;
static constexpr uint LevelExact = 8;

GeoClueAgent::GeoClueAgent(System *system, QObject *parent)
    : QObject(parent)
    , m_system(system)
{
    auto bus = QDBusConnection::systemBus();
    bus.registerObject(AgentPath, this, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties);
    // GeoClue quits a minute after its last client and is started again by
    // the next one, which then waits for an agent: register each time it
    // appears, and once now in case it is already running. Registering
    // never starts it (no activation), so it is not kept awake.
    m_watcher = new QDBusServiceWatcher(QString::fromLatin1(Service), bus,
                                        QDBusServiceWatcher::WatchForRegistration, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceRegistered, this, &GeoClueAgent::registerWithGeoClue);
    registerWithGeoClue();
    m_lastLevel = maxAccuracyLevel();
    connect(m_system, &System::settingsChanged, this, &GeoClueAgent::announceAccuracy);
}

uint GeoClueAgent::maxAccuracyLevel() const
{
    return m_system->locationAllowed() ? LevelExact : LevelNone;
}

bool GeoClueAgent::AuthorizeApp(const QString &desktopId, uint requestedAccuracyLevel, uint &allowedAccuracyLevel)
{
    const bool allowed = m_system->locationAllowed();
    allowedAccuracyLevel = allowed ? qMin(requestedAccuracyLevel, LevelExact) : LevelNone;
    qCInfo(lcGeoAgent, "%s asks for location (level %u): %s", qPrintable(desktopId), requestedAccuracyLevel,
           allowed ? "allowed" : "Location is off");
    return allowed;
}

void GeoClueAgent::registerWithGeoClue()
{
    // Only when GeoClue already runs: an activating call would start it at
    // every shell start and keep it from quitting.
    DBusAsync::call(QDBusConnection::systemBus(), QString::fromLatin1(Service),
                    QStringLiteral("/org/freedesktop/GeoClue2/Manager"),
                    QStringLiteral("org.freedesktop.GeoClue2.Manager"), QStringLiteral("AddAgent"),
                    {QStringLiteral("org.wildos.Shell")}, this, [](const QDBusMessage &reply) {
                        if (reply.type() == QDBusMessage::ErrorMessage) {
                            qCWarning(lcGeoAgent, "could not register with GeoClue: %s",
                                      qPrintable(reply.errorMessage()));
                        } else {
                            qCInfo(lcGeoAgent, "registered with GeoClue as its agent");
                        }
                    },
                    false);
}

void GeoClueAgent::announceAccuracy()
{
    const uint level = maxAccuracyLevel();
    if (level == m_lastLevel) {
        return;
    }
    m_lastLevel = level;
    // GeoClue follows the agent's MaxAccuracyLevel and stops what is
    // running when the switch goes off.
    QDBusMessage changed = QDBusMessage::createSignal(QString::fromLatin1(AgentPath),
                                                      QStringLiteral("org.freedesktop.DBus.Properties"),
                                                      QStringLiteral("PropertiesChanged"));
    changed << QStringLiteral("org.freedesktop.GeoClue2.Agent")
            << QVariantMap{{QStringLiteral("MaxAccuracyLevel"), QVariant::fromValue(level)}} << QStringList();
    QDBusConnection::systemBus().send(changed);
}
