#include "link.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDBusUnixFileDescriptor>
#include <QDBusVariant>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <memory>

namespace {
const QString SERVICE = QStringLiteral("org.wildos.Link");
const QString PATH = QStringLiteral("/org/wildos/Link");
const QString IFACE = QStringLiteral("org.wildos.Link");

// A dictionary inside a variant arrives as a QDBusArgument; the switches
// may be a{sv} or a{sb}.
QVariantMap dict(const QVariant &v)
{
    if (v.userType() != qMetaTypeId<QDBusArgument>()) {
        return v.toMap();
    }
    const QDBusArgument arg = v.value<QDBusArgument>();
    QVariantMap out;
    if (arg.currentSignature() == QLatin1String("a{sb}")) {
        QMap<QString, bool> m;
        arg >> m;
        for (auto it = m.cbegin(); it != m.cend(); ++it) {
            out.insert(it.key(), it.value());
        }
        return out;
    }
    arg >> out;
    for (auto it = out.begin(); it != out.end(); ++it) {
        if (it->userType() == qMetaTypeId<QDBusArgument>()) {
            *it = dict(*it);
        }
    }
    return out;
}

QString json(const QJsonObject &o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}
} // namespace

Link::Link(QObject *parent)
    : QObject(parent)
{
    m_pairing = {{"state", "idle"}};
    QDBusConnection b = bus();
    m_watcher = new QDBusServiceWatcher(SERVICE, b, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] { refresh(); });
    b.connect(SERVICE, PATH, IFACE, "DeviceChanged", this, SLOT(onDeviceChanged(QString)));
    b.connect(SERVICE, PATH, IFACE, "DeviceRemoved", this, SLOT(onDeviceChanged(QString)));
    b.connect(SERVICE, PATH, IFACE, "PresenceChanged", this, SLOT(onDeviceChanged(QString)));
    b.connect(SERVICE, PATH, IFACE, "PairingChanged", this, SLOT(onPairingOpen(bool)));
    b.connect(SERVICE, PATH, IFACE, "PairingCode", this, SLOT(onPairingCode(QString, QString, QString, QString)));
    b.connect(SERVICE, PATH, IFACE, "PairingFinished", this, SLOT(onPairingFinished(QString, QString, QString)));
    // Pairing mode lasts two minutes (Protocol v1); the daemon ends it, and
    // this only keeps a stale sheet from staying up if that signal is lost.
    m_pairingClock.setSingleShot(true);
    m_pairingClock.setInterval(125 * 1000);
    connect(&m_pairingClock, &QTimer::timeout, this, [this] { setPairing({{"state", "idle"}}); });
    refresh();
}

QDBusConnection Link::bus() const
{
    return qEnvironmentVariable("WILDOS_LINK_BUS") == QLatin1String("session") ? QDBusConnection::sessionBus()
                                                                              : QDBusConnection::systemBus();
}

QString Link::summary() const
{
    if (!m_available) {
        return tr("Not set up");
    }
    if (m_computer.isEmpty()) {
        return tr("Not paired");
    }
    const QString name = m_computer.value("name").toString();
    if (!m_computer.value("reachable").toBool()) {
        return tr("%1, not connected").arg(name);
    }
    return m_computer.value("presence") == QLatin1String("away") ? tr("%1, away").arg(name) : tr("%1, nearby").arg(name);
}

void Link::refresh()
{
    QDBusConnection b = bus();
    const bool running = b.interface() && b.interface()->isServiceRegistered(SERVICE);
    bool activatable = false;
    if (!running && b.interface()) {
        const QDBusReply<QStringList> names = b.interface()->call("ListActivatableNames");
        activatable = names.isValid() && names.value().contains(SERVICE);
    }
    const bool available = running || activatable;
    if (!available) {
        const bool was = m_available || !m_computer.isEmpty();
        m_available = false;
        m_computer.clear();
        if (was) {
            emit changed();
        }
        return;
    }
    QDBusMessage get = QDBusMessage::createMethodCall(SERVICE, PATH, QStringLiteral("org.freedesktop.DBus.Properties"), "Get");
    get << IFACE << QStringLiteral("Features");
    const QDBusReply<QDBusVariant> features = b.call(get, QDBus::Block, 2000);
    m_features = features.isValid() ? features.value().variant().toStringList() : QStringList();
    auto *w = new QDBusPendingCallWatcher(b.asyncCall(QDBusMessage::createMethodCall(SERVICE, PATH, IFACE, "Devices")), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        m_available = true;
        m_computer.clear();
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
            arg.beginArray();
            while (!arg.atEnd()) {
                QVariantMap d;
                arg >> d;
                for (auto it = d.begin(); it != d.end(); ++it) {
                    if (it->userType() == qMetaTypeId<QDBusArgument>()) {
                        *it = it.key() == QLatin1String("features") ? QVariant(qdbus_cast<QStringList>(*it)) : QVariant(dict(*it));
                    }
                }
                // One computer for v1: the first paired desktop.
                if (m_computer.isEmpty() && d.value("paired").toBool() && d.value("type") == QLatin1String("desktop")) {
                    m_computer = d;
                }
            }
            arg.endArray();
        }
        emit changed();
    });
}

void Link::onDeviceChanged(const QString &)
{
    refresh();
}

// The daemon's pairing signals, as one state for the sheet.
void Link::onPairingOpen(bool open)
{
    const QString s = m_pairing.value("state").toString();
    if (open && s == QLatin1String("idle")) {
        setPairing({{"state", "open"}});
    } else if (!open && (s == QLatin1String("open") || s == QLatin1String("code") || s == QLatin1String("waiting"))) {
        setPairing({{"state", "idle"}});
    }
}

void Link::onPairingCode(const QString &pairingId, const QString &code, const QString &peerName, const QString &peerType)
{
    m_pairingId = pairingId;
    setPairing({{"state", "code"}, {"code", code}, {"name", peerName}, {"type", peerType}});
}

void Link::onPairingFinished(const QString &pairingId, const QString &id, const QString &reason)
{
    if (!m_pairingId.isEmpty() && pairingId != m_pairingId) {
        return;
    }
    if (!id.isEmpty()) {
        setPairing({{"state", "paired"}, {"device", id}});
        return;
    }
    // Cancelled on this phone: nothing to tell the person.
    if (reason == QLatin1String("cancelled")) {
        setPairing({{"state", "idle"}});
        return;
    }
    const QString why = reason == QLatin1String("refused") ? tr("Pairing was turned down on the computer.")
                      : reason == QLatin1String("timeout") ? tr("The computer did not confirm in time.")
                      : reason == QLatin1String("mismatch") ? tr("The codes did not match, so nothing was paired.")
                      : tr("Pairing did not finish. Try again.");
    setPairing({{"state", "failed"}, {"why", why}});
}

void Link::setPairing(const QVariantMap &state)
{
    m_pairing = state;
    const QString s = state.value("state").toString();
    if (s == QLatin1String("idle") || s == QLatin1String("paired") || s == QLatin1String("failed")) {
        m_pairingClock.stop();
    } else if (!m_pairingClock.isActive()) {
        m_pairingClock.start();
    }
    emit pairingChanged();
    if (s == QLatin1String("paired")) {
        refresh();
    }
}

QString Link::errorText(const QString &name, const QString &fallback) const
{
    if (name.endsWith(QLatin1String(".NotReachable"))) {
        return tr("%1 is not connected").arg(m_computer.value("name").toString());
    }
    if (name.endsWith(QLatin1String(".FeatureOff"))) {
        return tr("Turned off on the computer");
    }
    if (name.endsWith(QLatin1String(".Busy"))) {
        return tr("Pairing is busy. Try again in a moment.");
    }
    return fallback;
}

void Link::call(const QString &method, const QVariantList &args, const QString &failure)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(SERVICE, PATH, IFACE, method);
    msg.setArguments(args);
    auto *w = new QDBusPendingCallWatcher(bus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, failure](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        if (reply.type() == QDBusMessage::ErrorMessage) {
            qWarning("wild-settings: link: %s: %s", qPrintable(reply.errorName()), qPrintable(reply.errorMessage()));
            emit message(errorText(reply.errorName(), failure));
        }
    });
}

// Over the USB cable for now: the daemon has no Bluetooth LE pairing yet.
void Link::startPairing()
{
    setPairing({{"state", "open"}});
    QDBusMessage msg = QDBusMessage::createMethodCall(SERVICE, PATH, IFACE, "Pair");
    msg << QStringLiteral("usb");
    auto *w = new QDBusPendingCallWatcher(bus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QString> reply = *w;
        if (reply.isError()) {
            qWarning("wild-settings: link: %s", qPrintable(reply.error().message()));
            setPairing({{"state", "failed"}, {"why", errorText(reply.error().name(), tr("Pairing could not start."))}});
            return;
        }
        m_pairingId = reply.value();
    });
}

void Link::confirmPairing()
{
    if (m_pairingId.isEmpty() || m_pairing.value("state") != QLatin1String("code")) {
        return;
    }
    QVariantMap waiting = m_pairing;
    waiting.insert("state", "waiting");
    setPairing(waiting);
    call("ConfirmPairing", {m_pairingId, true}, tr("Pairing failed"));
}

void Link::stopPairing()
{
    const QString s = m_pairing.value("state").toString();
    if (s == QLatin1String("code") && !m_pairingId.isEmpty()) {
        call("ConfirmPairing", {m_pairingId, false}, QString());
    }
    setPairing({{"state", "idle"}});
    if (s != QLatin1String("failed") && s != QLatin1String("idle")) {
        call("CancelPairing", {}, QString());
    }
}

void Link::unpair()
{
    const QString device = m_computer.value("id").toString();
    if (!device.isEmpty()) {
        call("Unpair", {device}, tr("Could not unpair"));
    }
}

bool Link::featureOn(const QString &feature) const
{
    return m_computer.value("enabled").toMap().value(feature, false).toBool();
}

void Link::setFeature(const QString &feature, bool on)
{
    const QString device = m_computer.value("id").toString();
    if (device.isEmpty()) {
        return;
    }
    // Shown at once; DeviceChanged then confirms it, or the refresh after
    // an error puts it back.
    QVariantMap enabled = m_computer.value("enabled").toMap();
    enabled.insert(feature, on);
    m_computer.insert("enabled", enabled);
    emit changed();
    QDBusMessage msg = QDBusMessage::createMethodCall(SERVICE, PATH, IFACE, "SetFeature");
    msg << device << feature << on;
    auto *w = new QDBusPendingCallWatcher(bus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError()) {
            emit message(tr("Could not change that"));
        }
        refresh();
    });
}

void Link::lockComputer()
{
    const QString device = m_computer.value("id").toString();
    if (device.isEmpty()) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(SERVICE, PATH, IFACE, "Send");
    msg << device << QStringLiteral("wildos.lock.request") << json({});
    const QString name = m_computer.value("name").toString();
    auto *w = new QDBusPendingCallWatcher(bus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, name](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        emit message(reply.type() == QDBusMessage::ErrorMessage ? errorText(reply.errorName(), tr("Could not lock it"))
                                                               : tr("%1 is locked").arg(name));
    });
}

void Link::sendFiles(const QStringList &paths)
{
    const QString device = m_computer.value("id").toString();
    if (device.isEmpty() || paths.isEmpty()) {
        return;
    }
    qint64 total = 0;
    for (const QString &p : paths) {
        total += QFileInfo(p).size();
    }
    auto left = std::make_shared<int>(int(paths.size()));
    auto failed = std::make_shared<int>(0);
    const QString name = m_computer.value("name").toString();
    for (const QString &p : paths) {
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly)) {
            ++*failed;
            --*left;
            continue;
        }
        const QFileInfo info(p);
        const QJsonObject body{{"filename", info.fileName()},
                               {"lastModified", info.lastModified().toMSecsSinceEpoch()},
                               {"numberOfFiles", int(paths.size())},
                               {"totalPayloadSize", total}};
        QDBusMessage msg = QDBusMessage::createMethodCall(SERVICE, PATH, IFACE, "SendPayload");
        msg << device << QStringLiteral("kdeconnect.share.request") << json(body)
            << QVariant::fromValue(QDBusUnixFileDescriptor(f.handle())) << qlonglong(info.size());
        auto *w = new QDBusPendingCallWatcher(bus().asyncCall(msg), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, left, failed, name, n = int(paths.size())](QDBusPendingCallWatcher *w) {
            w->deleteLater();
            if (w->isError()) {
                ++*failed;
            }
            if (--*left > 0) {
                return;
            }
            if (*failed == 0) {
                emit message(n == 1 ? tr("Sent to %1").arg(name) : tr("%1 files sent to %2").arg(n).arg(name));
            } else {
                emit message(*failed == n ? tr("Nothing could be sent") : tr("%1 of %2 could not be sent").arg(*failed).arg(n));
            }
        });
    }
    if (*left == 0 && *failed > 0) {
        emit message(tr("Nothing could be sent"));
    }
}

QVariantList Link::listFiles(const QString &folder) const
{
    QVariantList out;
    const QDir dir(folder);
    for (const QFileInfo &f : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase)) {
        out.append(QVariantMap{{"name", f.fileName()}, {"path", f.filePath()}, {"folder", true}, {"size", 0}});
    }
    for (const QFileInfo &f : dir.entryInfoList(QDir::Files, QDir::Time)) {
        out.append(QVariantMap{{"name", f.fileName()}, {"path", f.filePath()}, {"folder", false}, {"size", f.size()}});
    }
    return out;
}
