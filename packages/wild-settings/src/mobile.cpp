#include "mobile.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDBusConnectionInterface>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QXmlStreamReader>

// SetCurrentModes takes the allowed and preferred modes as one (uu) struct.
struct ModemModes {
    uint allowed = 0;
    uint preferred = 0;
};
Q_DECLARE_METATYPE(ModemModes)

QDBusArgument &operator<<(QDBusArgument &arg, const ModemModes &m)
{
    arg.beginStructure();
    arg << m.allowed << m.preferred;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, ModemModes &m)
{
    arg.beginStructure();
    arg >> m.allowed >> m.preferred;
    arg.endStructure();
    return arg;
}

namespace {
const QString MM = QStringLiteral("org.freedesktop.ModemManager1");
const QString MM_PATH = QStringLiteral("/org/freedesktop/ModemManager1");
const QString MODEM = QStringLiteral("org.freedesktop.ModemManager1.Modem");
const QString MODEM_3GPP = QStringLiteral("org.freedesktop.ModemManager1.Modem.Modem3gpp");
const QString SIM = QStringLiteral("org.freedesktop.ModemManager1.Sim");
const QString CELL_BROADCAST = QStringLiteral("org.freedesktop.ModemManager1.Modem.CellBroadcast");
const QString NM = QStringLiteral("org.freedesktop.NetworkManager");
const QString NM_PATH = QStringLiteral("/org/freedesktop/NetworkManager");
const QString NM_SETTINGS = QStringLiteral("/org/freedesktop/NetworkManager/Settings");
const QString PROPS = QStringLiteral("org.freedesktop.DBus.Properties");

// MMModemState
enum State { Failed = -1, Locked = 2, Disabled = 3, Enabling = 5, Enabled = 6, Searching = 7 };
// MMModemStateFailedReason
enum FailedReason { SimMissing = 2, SimError = 3, EsimWithoutProfiles = 5 };
// MMModemLock
enum Lock { LockNone = 1, LockSimPin = 2, LockSimPuk = 4 };
// MMModemMode, without CS (circuit switched calls), which rides along with
// 2G and 3G on some modems and is not a kind of network to pick.
enum Mode : uint { Mode2g = 2, Mode3g = 4, Mode4g = 8, Mode5g = 16, Generations = 2 | 4 | 8 | 16 };
// MM_MODEM_3GPP_FACILITY_SIM
constexpr uint FacilitySim = 1;

const QList<QPair<QString, uint>> &generations()
{
    static const QList<QPair<QString, uint>> g = {{"2G", Mode2g}, {"3G", Mode3g}, {"4G", Mode4g}, {"5G", Mode5g}};
    return g;
}

uint bitFor(const QString &type)
{
    for (const auto &g : generations()) {
        if (g.first == type) {
            return g.second;
        }
    }
    return 0;
}

uint newestOf(uint modes)
{
    uint newest = 0;
    for (const auto &g : generations()) {
        if (modes & g.second) {
            newest = g.second;
        }
    }
    return newest;
}

QDBusMessage call(const QString &service, const QString &path, const QString &iface, const QString &method,
                  const QVariantList &args = {})
{
    QDBusMessage msg = QDBusMessage::createMethodCall(service, path, iface, method);
    msg.setArguments(args);
    return QDBusConnection::systemBus().call(msg, QDBus::Block, 5000);
}

QVariantMap getAll(const QString &service, const QString &path, const QString &iface)
{
    const QDBusMessage r = call(service, path, PROPS, "GetAll", {iface});
    QVariantMap out;
    if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) {
        r.arguments().first().value<QDBusArgument>() >> out;
    }
    return out;
}

// The child nodes and the interfaces of one object, from its introspection.
void introspect(const QString &service, const QString &path, QStringList *children, QStringList *interfaces)
{
    QDBusReply<QString> xml = call(service, path, "org.freedesktop.DBus.Introspectable", "Introspect");
    if (!xml.isValid()) {
        return;
    }
    QXmlStreamReader r(xml.value());
    int depth = 0;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            ++depth;
            if (r.name() == QLatin1String("node") && depth == 2 && children) {
                children->append(r.attributes().value("name").toString());
            } else if (r.name() == QLatin1String("interface") && depth == 2 && interfaces) {
                interfaces->append(r.attributes().value("name").toString());
            }
        } else if (r.isEndElement()) {
            --depth;
        }
    }
}

QList<QPair<uint, uint>> pairList(const QVariant &v)
{
    QList<QPair<uint, uint>> out;
    if (!v.canConvert<QDBusArgument>()) {
        return out;
    }
    const QDBusArgument arg = v.value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd()) {
        ModemModes m;
        arg >> m;
        out.append({m.allowed, m.preferred});
    }
    arg.endArray();
    return out;
}

QPair<uint, uint> pairOf(const QVariant &v)
{
    if (!v.canConvert<QDBusArgument>()) {
        return {0, 0};
    }
    ModemModes m;
    v.value<QDBusArgument>() >> m;
    return {m.allowed, m.preferred};
}

QMap<uint, uint> uintMap(const QVariant &v)
{
    QMap<uint, uint> out;
    if (!v.canConvert<QDBusArgument>()) {
        return out;
    }
    const QDBusArgument arg = v.value<QDBusArgument>();
    arg.beginMap();
    while (!arg.atEnd()) {
        uint k = 0, value = 0;
        arg.beginMapEntry();
        arg >> k >> value;
        arg.endMapEntry();
        out.insert(k, value);
    }
    arg.endMap();
    return out;
}

using NMSettings = QMap<QString, QVariantMap>;

QString manualFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/wildos-mobile-network";
}
} // namespace

Mobile::Mobile(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<ModemModes>();
    qDBusRegisterMetaType<NMSettings>();
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(300);
    connect(&m_refresh, &QTimer::timeout, this, &Mobile::refresh);
    QDBusConnection bus = QDBusConnection::systemBus();
    // Modems coming and going, and any property of theirs: state, SIM,
    // operator, modes, signal.
    bus.connect(MM, QString(), PROPS, "PropertiesChanged", this, SLOT(scheduleRefresh()));
    bus.connect(MM, MM_PATH, "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", this, SLOT(scheduleRefresh()));
    bus.connect(MM, MM_PATH, "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved", this, SLOT(scheduleRefresh()));
    // The mobile data connection being added, changed or removed.
    bus.connect(NM, NM_SETTINGS, NM + ".Settings", "NewConnection", this, SLOT(scheduleRefresh()));
    bus.connect(NM, NM_SETTINGS, NM + ".Settings", "ConnectionRemoved", this, SLOT(scheduleRefresh()));
    bus.connect(NM, QString(), NM + ".Settings.Connection", "Updated", this, SLOT(scheduleRefresh()));
    // ModemManager is only asked once it is running: a call would start
    // it, and while the modem is still coming up it is held back behind
    // qcom-modem-setup for up to 45 s, which kept first-run setup off the
    // screen on a new phone. It is read again as soon as it appears.
    auto *names = new QDBusServiceWatcher(MM, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(names, &QDBusServiceWatcher::serviceRegistered, this, &Mobile::scheduleRefresh);
    refresh();
}

void Mobile::scheduleRefresh()
{
    if (!m_refresh.isActive()) {
        m_refresh.start();
    }
}

void Mobile::refresh()
{
    m_modem.clear();
    m_sim.clear();
    m_state = 0;
    m_failedReason = 0;
    m_unlockRequired = 0;
    m_pinRetries = -1;
    m_pukRetries = -1;
    m_facilityLocks = 0;
    m_operator.clear();
    m_supported.clear();
    m_current = {0, 0};
    m_cellBroadcast = false;

    QStringList modems;
    if (QDBusConnection::systemBus().interface()->isServiceRegistered(MM)) {
        introspect(MM, MM_PATH + "/Modem", &modems, nullptr);
    }
    // One modem: phones have one, and a second SIM is a slot of the same
    // modem (SimSlots), not a second modem.
    if (!modems.isEmpty()) {
        const QString path = MM_PATH + "/Modem/" + modems.first();
        const QVariantMap p = getAll(MM, path, MODEM);
        if (!p.isEmpty()) {
            m_modem = path;
            m_state = p.value("State").toInt();
            m_failedReason = p.value("StateFailedReason").toUInt();
            const QString sim = p.value("Sim").value<QDBusObjectPath>().path();
            if (!sim.isEmpty() && sim != "/" && m_failedReason != SimMissing) {
                m_sim = sim;
            }
            m_unlockRequired = p.value("UnlockRequired").toUInt();
            const QMap<uint, uint> retries = uintMap(p.value("UnlockRetries"));
            m_pinRetries = retries.contains(LockSimPin) ? int(retries.value(LockSimPin)) : -1;
            m_pukRetries = retries.contains(LockSimPuk) ? int(retries.value(LockSimPuk)) : -1;
            m_supported = pairList(p.value("SupportedModes"));
            m_current = pairOf(p.value("CurrentModes"));

            QStringList interfaces;
            introspect(MM, path, nullptr, &interfaces);
            m_cellBroadcast = interfaces.contains(CELL_BROADCAST);
            if (interfaces.contains(MODEM_3GPP)) {
                const QVariantMap g = getAll(MM, path, MODEM_3GPP);
                m_operator = g.value("OperatorName").toString().trimmed();
                m_facilityLocks = g.value("EnabledFacilityLocks").toUInt();
            }
        }
    }
    loadManual();
    refreshConnection();
    ensureConnection();
    emit changed();
}

void Mobile::refreshConnection()
{
    m_connection.clear();
    m_connectionUuid.clear();
    m_homeOnly = true;
    m_apn.clear();
    m_apnAuto = true;
    QDBusReply<QList<QDBusObjectPath>> conns = call(NM, NM_SETTINGS, NM + ".Settings", "ListConnections");
    if (!conns.isValid()) {
        return;
    }
    for (const QDBusObjectPath &c : conns.value()) {
        QDBusReply<NMSettings> s = call(NM, c.path(), NM + ".Settings.Connection", "GetSettings");
        if (!s.isValid() || s.value().value("connection").value("type").toString() != "gsm") {
            continue;
        }
        const QVariantMap gsm = s.value().value("gsm");
        m_connection = c.path();
        m_connectionUuid = s.value().value("connection").value("uuid").toString();
        m_homeOnly = gsm.value("home-only", false).toBool();
        m_apn = gsm.value("apn").toString();
        m_apnAuto = gsm.value("auto-config", false).toBool() || m_apn.isEmpty();
        return;
    }
}

// NetworkManager never makes a mobile broadband connection by itself, and
// without one the Data tile turns the radio on and nothing connects. One
// is made as soon as there is a SIM, the APN found from the SIM's carrier
// and roaming off, as a new Android phone starts.
void Mobile::ensureConnection()
{
    if (m_creating || !m_connection.isEmpty() || !simPresent()) {
        return;
    }
    m_creating = true;
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code) {
        if (code != 0) {
            setError(QString::fromUtf8(p->readAllStandardError()).trimmed());
        }
        p->deleteLater();
        scheduleRefresh();
    });
    p->start("nmcli", {"connection", "add", "type", "gsm", "ifname", "*", "con-name", tr("Mobile data"),
                       "gsm.auto-config", "yes", "gsm.home-only", "yes", "connection.autoconnect", "yes"});
}

QString Mobile::lock() const
{
    if (m_unlockRequired == 0 || m_unlockRequired == LockNone) {
        return {};
    }
    if (m_unlockRequired == LockSimPin) {
        return QStringLiteral("pin");
    }
    if (m_unlockRequired == LockSimPuk) {
        return QStringLiteral("puk");
    }
    return QStringLiteral("other");
}

bool Mobile::enabled() const
{
    return m_state >= Enabling;
}

bool Mobile::simLocked() const
{
    return lock() == "pin" || lock() == "puk" || (m_facilityLocks & FacilitySim);
}

QString Mobile::status() const
{
    if (!present()) {
        return {};
    }
    if (!simPresent()) {
        return tr("No SIM");
    }
    if (!lock().isEmpty()) {
        return tr("SIM locked");
    }
    if (!enabled()) {
        return tr("Off");
    }
    if (!m_operator.isEmpty()) {
        return m_operator;
    }
    return m_state == Searching ? tr("Searching") : tr("No network");
}

uint Mobile::supportedGenerations() const
{
    uint all = 0;
    for (const auto &s : m_supported) {
        all |= s.first;
    }
    return all & Generations;
}

QString Mobile::networkType() const
{
    const uint newest = newestOf(m_current.first & Generations);
    for (const auto &g : generations()) {
        if (g.second == newest) {
            return g.first;
        }
    }
    return {};
}

QStringList Mobile::networkTypes() const
{
    QStringList out;
    const uint all = supportedGenerations();
    for (auto it = generations().crbegin(); it != generations().crend(); ++it) {
        if (all & it->second) {
            out.append(it->first);
        }
    }
    return out;
}

bool Mobile::allow2g() const
{
    return (m_current.first & Mode2g) != 0;
}

QString Mobile::why(const QString &need) const
{
    if (!present()) {
        return tr("This phone has no modem Wild OS can use");
    }
    if (need == "modem") {
        return {};
    }
    if (!simPresent()) {
        if (m_failedReason == SimError) {
            return tr("The SIM card is not working. Try putting it in again");
        }
        if (m_failedReason == EsimWithoutProfiles) {
            return tr("The eSIM has no profile on it");
        }
        return tr("Insert a SIM card");
    }
    if (need == "inserted") {
        return {};
    }
    const QString l = lock();
    if (l == "pin") {
        return tr("Unlock the SIM with its PIN first");
    }
    if (l == "puk") {
        return tr("The SIM is blocked: unlock it with its PUK first");
    }
    if (l == "other") {
        return tr("The SIM is locked to another network");
    }
    if (m_state == Failed) {
        return tr("The modem is not working");
    }
    if (m_state < Disabled) {
        return tr("The modem is starting");
    }
    if (need == "sim") {
        return {};
    }
    return enabled() ? QString() : tr("Turn on Use SIM first");
}

void Mobile::mmCall(const QString &path, const QString &iface, const QString &method, const QVariantList &args,
                    int timeoutMs, const QString &failure)
{
    if (path.isEmpty()) {
        setError(failure);
        return;
    }
    clearError();
    QDBusMessage msg = QDBusMessage::createMethodCall(MM, path, iface, method);
    msg.setArguments(args);
    ++m_busy;
    emit changed();
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, timeoutMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, failure](QDBusPendingCallWatcher *w) {
        --m_busy;
        if (w->isError()) {
            setError(explain(w->error().name(), w->error().message(), failure));
        }
        w->deleteLater();
        emit changed();
        scheduleRefresh();
    });
}

// ModemManager's errors in words. A wrong PIN says how many tries are left,
// read again after the try.
QString Mobile::explain(const QString &name, const QString &message, const QString &failure) const
{
    if (name.endsWith(".IncorrectPassword")) {
        const QMap<uint, uint> retries = uintMap(
            QDBusReply<QDBusVariant>(call(MM, m_modem, PROPS, "Get", {MODEM, "UnlockRetries"})).value().variant());
        const int left = retries.contains(LockSimPin) ? int(retries.value(LockSimPin)) : -1;
        if (left == 1) {
            return tr("Wrong PIN. 1 try left before the SIM is blocked");
        }
        return left > 0 ? tr("Wrong PIN. %1 tries left").arg(left) : tr("Wrong PIN");
    }
    if (name.endsWith(".SimPuk")) {
        return tr("The SIM is blocked. It needs the PUK from your carrier");
    }
    if (name.endsWith(".Unauthorized")) {
        return tr("Wild OS was not allowed to change the modem");
    }
    if (name.endsWith(".Unsupported")) {
        return tr("This modem cannot do that");
    }
    return message.isEmpty() ? failure : failure + " (" + message + ")";
}

void Mobile::setEnabled(bool on)
{
    mmCall(m_modem, MODEM, "Enable", {on}, 60000, on ? tr("Could not turn the SIM on") : tr("Could not turn the SIM off"));
}

void Mobile::setNetworkType(const QString &type)
{
    const uint newest = bitFor(type);
    if (newest == 0) {
        return;
    }
    applyModes(newest, allow2g() || newest == Mode2g);
}

void Mobile::setAllow2g(bool on)
{
    uint newest = newestOf(m_current.first & Generations);
    if (!on && newest == Mode2g) {
        // 2G only, and 2G no longer allowed: the next kind the modem has.
        for (const auto &g : generations()) {
            if (g.second != Mode2g && (supportedGenerations() & g.second)) {
                newest = g.second;
                break;
            }
        }
    }
    if (newest == 0) {
        newest = newestOf(supportedGenerations());
    }
    applyModes(newest, on);
}

// Every kind of network up to the newest asked for (Android's "preferred
// network type"), the newest preferred, 2G left out unless allowed. Only
// a combination the modem lists in SupportedModes is sent.
void Mobile::applyModes(uint newest, bool with2g)
{
    const uint all = supportedGenerations();
    uint allowed = 0;
    for (const auto &g : generations()) {
        if (g.second <= newest && (all & g.second)) {
            allowed |= g.second;
        }
    }
    if (!with2g && newest != Mode2g) {
        allowed &= ~uint(Mode2g);
    }
    if (allowed == 0) {
        setError(tr("This modem cannot use that kind of network"));
        return;
    }
    const QPair<uint, uint> *pick = nullptr;
    const uint preferred = allowed == newest ? 0 : newest;
    for (const uint want : {preferred, 0u}) {
        for (const auto &s : m_supported) {
            if ((s.first & Generations) == allowed && s.second == want) {
                pick = &s;
                break;
            }
        }
        if (pick) {
            break;
        }
    }
    if (!pick) {
        for (const auto &s : m_supported) {
            if ((s.first & Generations) == allowed) {
                pick = &s;
                break;
            }
        }
    }
    if (!pick) {
        setError(tr("This modem cannot use that combination of networks"));
        return;
    }
    ModemModes m{pick->first, pick->second};
    mmCall(m_modem, MODEM, "SetCurrentModes", {QVariant::fromValue(m)}, 30000, tr("Could not change the network type"));
}

void Mobile::setRoaming(bool on)
{
    clearError();
    QStringList args;
    if (m_connectionUuid.isEmpty()) {
        args = {"connection", "add", "type", "gsm", "ifname", "*", "con-name", tr("Mobile data"),
                "gsm.auto-config", "yes", "connection.autoconnect", "yes"};
    } else {
        args = {"connection", "modify", m_connectionUuid};
    }
    args << "gsm.home-only" << (on ? "no" : "yes");
    m_homeOnly = !on;
    emit changed();
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code) {
        if (code != 0) {
            setError(QString::fromUtf8(p->readAllStandardError()).trimmed());
        }
        p->deleteLater();
        scheduleRefresh();
    });
    p->start("nmcli", args);
}

void Mobile::setApn(const QString &value)
{
    clearError();
    const QString apn = value.trimmed();
    QStringList args;
    if (m_connectionUuid.isEmpty()) {
        args = {"connection", "add", "type", "gsm", "ifname", "*", "con-name", tr("Mobile data"),
                "gsm.home-only", "yes", "connection.autoconnect", "yes"};
    } else {
        args = {"connection", "modify", m_connectionUuid};
    }
    args << "gsm.auto-config" << (apn.isEmpty() ? "yes" : "no") << "gsm.apn" << apn;
    const QString uuid = m_connectionUuid;
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p, uuid](int code) {
        if (code != 0) {
            setError(QString::fromUtf8(p->readAllStandardError()).trimmed());
        } else if (!uuid.isEmpty() && enabled()) {
            // A connection in use keeps its old APN until it is brought up
            // again; with data off this fails and nothing changes.
            QDBusReply<QDBusVariant> wwan = call(NM, NM_PATH, PROPS, "Get", {NM, "WwanEnabled"});
            if (wwan.isValid() && wwan.value().variant().toBool()) {
                QProcess::startDetached("nmcli", {"connection", "up", uuid});
            }
        }
        p->deleteLater();
        scheduleRefresh();
    });
    p->start("nmcli", args);
}

void Mobile::setSimLock(bool on, const QString &pin)
{
    mmCall(m_sim, SIM, "EnablePin", {pin, on}, 30000,
           on ? tr("Could not lock the SIM") : tr("Could not turn off the SIM lock"));
}

void Mobile::changePin(const QString &oldPin, const QString &newPin)
{
    mmCall(m_sim, SIM, "ChangePin", {oldPin, newPin}, 30000, tr("Could not change the SIM PIN"));
}

void Mobile::unlock(const QString &pin)
{
    mmCall(m_sim, SIM, "SendPin", {pin}, 30000, tr("Could not unlock the SIM"));
}

void Mobile::unlockWithPuk(const QString &puk, const QString &newPin)
{
    mmCall(m_sim, SIM, "SendPuk", {puk, newPin}, 30000, tr("Could not unblock the SIM"));
}

void Mobile::scanNetworks()
{
    if (m_scanning || m_modem.isEmpty()) {
        return;
    }
    clearError();
    m_scanning = true;
    m_networks.clear();
    emit networksChanged();
    QDBusMessage msg = QDBusMessage::createMethodCall(MM, m_modem, MODEM_3GPP, "Scan");
    // A full scan of every band takes a modem a minute or two.
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, 240000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        m_scanning = false;
        const QDBusMessage r = w->reply();
        if (w->isError()) {
            setError(explain(w->error().name(), w->error().message(), tr("Could not look for networks")));
        } else if (!r.arguments().isEmpty()) {
            const QDBusArgument arg = r.arguments().first().value<QDBusArgument>();
            QStringList seen;
            arg.beginArray();
            while (!arg.atEnd()) {
                QVariantMap n;
                arg >> n;
                const QString code = n.value("operator-code").toString();
                if (code.isEmpty() || seen.contains(code)) {
                    continue;
                }
                seen.append(code);
                QString name = n.value("operator-long").toString().trimmed();
                if (name.isEmpty()) {
                    name = n.value("operator-short").toString().trimmed();
                }
                // MMModem3gppNetworkAvailability: 2 current, 3 forbidden.
                const uint availability = n.value("status").toUInt();
                m_networks.append(QVariantMap{{"code", code},
                                              {"name", name.isEmpty() ? code : name},
                                              {"current", availability == 2},
                                              {"forbidden", availability == 3}});
            }
            arg.endArray();
        }
        w->deleteLater();
        emit networksChanged();
    });
}

void Mobile::selectNetwork(const QString &code, const QString &name)
{
    if (m_modem.isEmpty()) {
        return;
    }
    clearError();
    QDBusMessage msg = QDBusMessage::createMethodCall(MM, m_modem, MODEM_3GPP, "Register");
    msg.setArguments({code});
    ++m_busy;
    emit changed();
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, 180000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, code, name](QDBusPendingCallWatcher *w) {
        --m_busy;
        if (w->isError()) {
            setError(explain(w->error().name(), w->error().message(),
                             code.isEmpty() ? tr("Could not register automatically") : tr("Could not register with %1").arg(name)));
        } else {
            saveManual(code, name);
        }
        w->deleteLater();
        emit changed();
        scheduleRefresh();
    });
}

// ModemManager keeps a network picked by hand for as long as it has the
// modem, and has no property saying so; it is noted in the runtime folder
// with the modem's path, so a new modem object (a restart of ModemManager
// or of the phone) reads as automatic again, which it is.
void Mobile::loadManual()
{
    m_manualCode.clear();
    m_manualName.clear();
    QFile f(manualFile());
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    const QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
    if (lines.size() >= 3 && lines.at(0) == m_modem && !m_modem.isEmpty()) {
        m_manualCode = lines.at(1);
        m_manualName = lines.at(2);
    }
}

void Mobile::saveManual(const QString &code, const QString &name)
{
    if (code.isEmpty()) {
        QFile::remove(manualFile());
    } else {
        QFile f(manualFile());
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write((m_modem + '\n' + code + '\n' + name + '\n').toUtf8());
        }
    }
    loadManual();
}

void Mobile::setError(const QString &message)
{
    m_error = message;
    emit errorChanged();
}

void Mobile::clearError()
{
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit errorChanged();
    }
}
