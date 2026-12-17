#include "neard.h"
#include "dbustypes.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>

namespace {
const QString NEARD = QStringLiteral("org.neard");
const QString MANAGER_PATH = QStringLiteral("/org/neard");
const QString AGENT_MANAGER = QStringLiteral("org.neard.AgentManager");
const QString ADAPTER = QStringLiteral("org.neard.Adapter");
const QString TAG = QStringLiteral("org.neard.Tag");
const QString DEVICE = QStringLiteral("org.neard.Device");
const QString PROPERTIES = QStringLiteral("org.freedesktop.DBus.Properties");
const QString OBJECT_MANAGER = QStringLiteral("org.freedesktop.DBus.ObjectManager");

const QString NDEF_AGENT_PATH = QStringLiteral("/org/wildos/Nfc/NdefAgent");
const QString HANDOVER_AGENT_PATH = QStringLiteral("/org/wildos/Nfc/HandoverAgent");

// neard looks agents up by each record's type: urn:nfc:wkt:<name> for
// well-known records (a smart poster counts as U), the MIME type for media
// records, matched exactly, so the spellings tags really use are all here.
const QStringList NDEF_TYPES = {
    QStringLiteral("urn:nfc:wkt:U"),
    QStringLiteral("urn:nfc:wkt:T"),
    QStringLiteral("text/vcard"),
    QStringLiteral("text/x-vcard"),
    QStringLiteral("text/x-vCard"),
    QStringLiteral("text/plain"),
    QStringLiteral("application/vnd.wfa.wsc"),
};

// A starting poll loop after a tag was taken away, or after unlocking,
// waits this long so a burst of changes ends in one call.
constexpr int SettleMs = 300;
constexpr int MaxRetryMs = 60 * 1000;
} // namespace

void NdefAgent::GetNDEF(const QVariantMap &values)
{
    // "NDEF" is the whole message; "Payload" is only the matching record's
    // payload, without its type, so it is not used.
    const QByteArray ndef = values.value(QStringLiteral("NDEF")).toByteArray();
    if (!ndef.isEmpty()) {
        emit received(ndef);
    }
}

void NdefAgent::Release()
{
    qInfo("wildos-nfc: neard released the NDEF agent");
}

void WifiHandoverAgent::PushOOB(const QVariantMap &values)
{
    const QByteArray wsc = values.value(QStringLiteral("WSC")).toByteArray();
    if (!wsc.isEmpty()) {
        QMetaObject::invokeMethod(this, [this, wsc] { emit received(wsc); }, Qt::QueuedConnection);
    }
}

QVariantMap WifiHandoverAgent::RequestOOB(const QVariantMap &)
{
    // The phone offers no Wi-Fi of its own to a peer over NFC.
    sendErrorReply(QStringLiteral("org.neard.HandoverAgent.Error.Failed"), QStringLiteral("Not offered"));
    return {};
}

void WifiHandoverAgent::Release()
{
    qInfo("wildos-nfc: neard released the Wi-Fi handover agent");
}

Neard::Neard(QObject *parent)
    : QObject(parent)
    , m_bus(QDBusConnection::systemBus())
{
    qDBusRegisterMetaType<InterfaceMap>();
    qDBusRegisterMetaType<ObjectMap>();

    m_bus.registerObject(NDEF_AGENT_PATH, &m_ndefAgent, QDBusConnection::ExportAllSlots);
    m_bus.registerObject(HANDOVER_AGENT_PATH, &m_handoverAgent, QDBusConnection::ExportAllSlots);
    connect(&m_ndefAgent, &NdefAgent::received, this, &Neard::ndefReceived);
    connect(&m_handoverAgent, &WifiHandoverAgent::received, this, &Neard::wscReceived);

    m_bus.connect(NEARD, QStringLiteral("/"), OBJECT_MANAGER, QStringLiteral("InterfacesAdded"), this,
                  SLOT(onInterfacesAdded(QDBusMessage)));
    m_bus.connect(NEARD, QStringLiteral("/"), OBJECT_MANAGER, QStringLiteral("InterfacesRemoved"), this,
                  SLOT(onInterfacesRemoved(QDBusMessage)));
    m_bus.connect(NEARD, QString(), PROPERTIES, QStringLiteral("PropertiesChanged"), this,
                  SLOT(onPropertiesChanged(QDBusMessage)));

    m_reconcile.setSingleShot(true);
    m_reconcile.setInterval(SettleMs);
    connect(&m_reconcile, &QTimer::timeout, this, &Neard::reconcile);
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &Neard::reconcile);

    auto *watcher = new QDBusServiceWatcher(NEARD, m_bus,
                                            QDBusServiceWatcher::WatchForRegistration
                                                | QDBusServiceWatcher::WatchForUnregistration,
                                            this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, &Neard::onNeardUp);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, &Neard::onNeardDown);
    if (m_bus.interface() && m_bus.interface()->isServiceRegistered(NEARD)) {
        onNeardUp();
    } else {
        qInfo("wildos-nfc: waiting for neard");
    }
}

void Neard::setWanted(bool wanted)
{
    if (wanted == m_wanted) {
        return;
    }
    m_wanted = wanted;
    for (Adapter &a : m_adapters) {
        a.failures = 0;
    }
    m_retry.stop();
    if (wanted) {
        scheduleReconcile();
    } else {
        // Stopping is not put off: the screen is going dark.
        m_reconcile.stop();
        reconcile();
    }
}

void Neard::onNeardUp()
{
    qInfo("wildos-nfc: neard is up");
    m_up = true;
    m_adapters.clear();
    m_targets.clear();
    registerAgents();
    loadObjects();
}

void Neard::onNeardDown()
{
    qInfo("wildos-nfc: neard went away");
    m_up = false;
    m_adapters.clear();
    m_targets.clear();
    m_retry.stop();
    m_reconcile.stop();
}

void Neard::registerAgents()
{
    auto call = [this](const QString &method, const QString &path, const QString &what) {
        QDBusMessage msg = QDBusMessage::createMethodCall(NEARD, MANAGER_PATH, AGENT_MANAGER, method);
        msg << QVariant::fromValue(QDBusObjectPath(path)) << what;
        auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [method, what](QDBusPendingCallWatcher *w) {
            if (w->isError()) {
                qWarning("wildos-nfc: %s %s: %s", qPrintable(method), qPrintable(what),
                         qPrintable(w->error().message()));
            }
            w->deleteLater();
        });
    };
    for (const QString &type : NDEF_TYPES) {
        call(QStringLiteral("RegisterNDEFAgent"), NDEF_AGENT_PATH, type);
    }
    call(QStringLiteral("RegisterHandoverAgent"), HANDOVER_AGENT_PATH, QStringLiteral("wifi"));
}

void Neard::loadObjects()
{
    QDBusMessage msg = QDBusMessage::createMethodCall(NEARD, QStringLiteral("/"), OBJECT_MANAGER,
                                                      QStringLiteral("GetManagedObjects"));
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<ObjectMap> reply = *w;
        w->deleteLater();
        if (!reply.isValid()) {
            qWarning("wildos-nfc: neard's objects: %s", qPrintable(reply.error().message()));
            return;
        }
        const ObjectMap objects = reply.value();
        for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
            addInterfaces(it.key().path(), it.value().keys(), it.value().value(ADAPTER));
        }
        scheduleReconcile();
    });
}

void Neard::addInterfaces(const QString &path, const QStringList &interfaces, const QVariantMap &adapterProps)
{
    if (interfaces.contains(ADAPTER)) {
        Adapter a;
        a.powered = adapterProps.value(QStringLiteral("Powered")).toBool();
        a.polling = adapterProps.value(QStringLiteral("Polling")).toBool();
        m_adapters.insert(path, a);
        qInfo("wildos-nfc: adapter %s, %s, %s", qPrintable(path), a.powered ? "powered" : "off",
              a.polling ? "polling" : "not polling");
    }
    if (interfaces.contains(TAG) || interfaces.contains(DEVICE)) {
        m_targets.insert(path);
    }
}

void Neard::onInterfacesAdded(const QDBusMessage &msg)
{
    const QList<QVariant> args = msg.arguments();
    if (args.size() < 2) {
        return;
    }
    const QString path = args.at(0).value<QDBusObjectPath>().path();
    const InterfaceMap ifaces = qdbus_cast<InterfaceMap>(args.at(1));
    addInterfaces(path, ifaces.keys(), ifaces.value(ADAPTER));
    if (ifaces.contains(TAG)) {
        qInfo("wildos-nfc: tag %s", qPrintable(path));
    }
    scheduleReconcile();
}

void Neard::onInterfacesRemoved(const QDBusMessage &msg)
{
    const QList<QVariant> args = msg.arguments();
    if (args.size() < 2) {
        return;
    }
    const QString path = args.at(0).value<QDBusObjectPath>().path();
    const QStringList ifaces = args.at(1).toStringList();
    if (ifaces.contains(ADAPTER)) {
        m_adapters.remove(path);
    }
    if (ifaces.contains(TAG) || ifaces.contains(DEVICE)) {
        m_targets.remove(path);
        scheduleReconcile();
    }
}

void Neard::onPropertiesChanged(const QDBusMessage &msg)
{
    const QList<QVariant> args = msg.arguments();
    if (args.size() < 2 || args.at(0).toString() != ADAPTER) {
        return;
    }
    auto it = m_adapters.find(msg.path());
    if (it == m_adapters.end()) {
        return;
    }
    const QVariantMap changed = qdbus_cast<QVariantMap>(args.at(1));
    if (changed.contains(QStringLiteral("Powered"))) {
        it->powered = changed.value(QStringLiteral("Powered")).toBool();
    }
    if (changed.contains(QStringLiteral("Polling"))) {
        it->polling = changed.value(QStringLiteral("Polling")).toBool();
    }
    scheduleReconcile();
}

void Neard::scheduleReconcile()
{
    if (!m_reconcile.isActive()) {
        m_reconcile.start();
    }
}

void Neard::reconcile()
{
    if (!m_up) {
        return;
    }
    for (auto it = m_adapters.begin(); it != m_adapters.end(); ++it) {
        const QString path = it.key();
        Adapter &a = it.value();
        if (a.busy) {
            continue;
        }
        bool targetHere = false;
        for (const QString &t : std::as_const(m_targets)) {
            targetHere = targetHere || t.startsWith(path + QLatin1Char('/'));
        }
        if (m_wanted && !a.polling && !targetHere && !m_retry.isActive()) {
            if (a.powered) {
                startPolling(path);
            } else {
                setPowered(path, true, [this, path] { startPolling(path); });
            }
        } else if (!m_wanted && a.polling) {
            stopPolling(path);
        }
    }
}

void Neard::startPolling(const QString &path)
{
    auto it = m_adapters.find(path);
    if (it == m_adapters.end() || !m_wanted) {
        return;
    }
    it->busy = true;
    // Initiator only: reading tags. Dual would also answer as a peer.
    QDBusMessage msg = QDBusMessage::createMethodCall(NEARD, path, ADAPTER, QStringLiteral("StartPollLoop"));
    msg << QStringLiteral("Initiator");
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, path](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        auto it = m_adapters.find(path);
        if (it == m_adapters.end()) {
            return;
        }
        it->busy = false;
        if (!w->isError()) {
            it->polling = true;
            it->failures = 0;
            qInfo("wildos-nfc: polling on %s", qPrintable(path));
            if (!m_wanted) {
                stopPolling(path);
            }
            return;
        }
        const QString error = w->error().message();
        if (error.contains(QLatin1String("busy"), Qt::CaseInsensitive)) {
            // A tag arrived as the loop was starting; it goes again once the
            // tag is taken away.
            return;
        }
        qWarning("wildos-nfc: StartPollLoop on %s: %s", qPrintable(path), qPrintable(error));
        // After the NFC switch was off, neard still thinks the adapter is
        // on while the kernel has it down: power it up and try again.
        it->powered = false;
        retryLater(path);
    });
}

void Neard::stopPolling(const QString &path)
{
    auto it = m_adapters.find(path);
    if (it == m_adapters.end()) {
        return;
    }
    it->busy = true;
    QDBusMessage msg = QDBusMessage::createMethodCall(NEARD, path, ADAPTER, QStringLiteral("StopPollLoop"));
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, path](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        auto it = m_adapters.find(path);
        if (it == m_adapters.end()) {
            return;
        }
        it->busy = false;
        if (w->isError()) {
            qWarning("wildos-nfc: StopPollLoop on %s: %s", qPrintable(path), qPrintable(w->error().message()));
        } else {
            qInfo("wildos-nfc: stopped polling on %s", qPrintable(path));
        }
        // Either way the loop is not running any more (neard's "not
        // polling" error says so too).
        it->polling = false;
        if (m_wanted) {
            scheduleReconcile();
        }
    });
}

void Neard::setPowered(const QString &path, bool on, std::function<void()> then)
{
    auto it = m_adapters.find(path);
    if (it == m_adapters.end()) {
        return;
    }
    it->busy = true;
    QDBusMessage msg = QDBusMessage::createMethodCall(NEARD, path, PROPERTIES, QStringLiteral("Set"));
    msg << ADAPTER << QStringLiteral("Powered") << QVariant::fromValue(QDBusVariant(on));
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, path, on, then](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        auto it = m_adapters.find(path);
        if (it == m_adapters.end()) {
            return;
        }
        it->busy = false;
        const QString error = w->isError() ? w->error().message() : QString();
        // "Device already enabled" means it is on, which is all we asked.
        if (w->isError() && !error.contains(QLatin1String("already"), Qt::CaseInsensitive)) {
            qWarning("wildos-nfc: powering %s %s: %s", qPrintable(path), on ? "on" : "off", qPrintable(error));
            retryLater(path);
            return;
        }
        it->powered = on;
        then();
    });
}

void Neard::retryLater(const QString &path)
{
    auto it = m_adapters.find(path);
    if (it == m_adapters.end() || !m_wanted) {
        return;
    }
    const int delay = qMin(MaxRetryMs, 1000 << qMin(it->failures, 6));
    it->failures++;
    m_retry.start(delay);
}
