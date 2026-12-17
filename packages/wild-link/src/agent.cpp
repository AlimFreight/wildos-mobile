#include "agent.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDBusUnixFileDescriptor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

#include <unistd.h>

namespace {
const QString SERVICE = QStringLiteral("org.wildos.Link");
const QString PATH = QStringLiteral("/org/wildos/Link");
const QString IFACE = QStringLiteral("org.wildos.Link");

QString compact(const QJsonObject &o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}
} // namespace

Module::Module(Agent *agent)
    : QObject(agent)
    , m_agent(agent)
{
}

Agent::Agent(QObject *parent)
    : QObject(parent)
{
}

void Agent::add(Module *module)
{
    m_modules.append(module);
}

QDBusConnection Agent::link() const
{
    return qEnvironmentVariable("WILDOS_LINK_BUS") == QLatin1String("session") ? QDBusConnection::sessionBus()
                                                                              : QDBusConnection::systemBus();
}

bool Agent::start()
{
    QDBusConnection session = QDBusConnection::sessionBus();
    if (!session.registerService("org.wildos.LinkAgent")) {
        qInfo("wild-link-agent: already running");
        return false;
    }
    session.registerObject("/org/wildos/LinkAgent", this, QDBusConnection::ExportScriptableSlots);

    QDBusConnection b = link();
    b.connect(SERVICE, PATH, IFACE, "PacketReceived", this, SLOT(onPacket(QString, QString, QString, qlonglong, bool)));
    b.connect(SERVICE, PATH, IFACE, "DeviceChanged", this, SLOT(onDeviceChanged(QString)));
    b.connect(SERVICE, PATH, IFACE, "DeviceRemoved", this, SLOT(onDeviceChanged(QString)));
    b.connect(SERVICE, PATH, IFACE, "PresenceChanged", this, SLOT(onDeviceChanged(QString)));
    auto *watcher = new QDBusServiceWatcher(SERVICE, b, QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, [this] { refresh(); });
    refresh();
    return true;
}

void Agent::refresh()
{
    QDBusConnection b = link();
    const QDBusMessage reply = b.call(QDBusMessage::createMethodCall(SERVICE, PATH, IFACE, "Devices"), QDBus::Block, 3000);
    const QString was = m_device;
    const QStringList wasFeatures = m_features;
    m_device.clear();
    m_deviceName.clear();
    m_features.clear();
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
        const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
        arg.beginArray();
        while (!arg.atEnd()) {
            QVariantMap d;
            arg >> d;
            if (m_device.isEmpty() && d.value("paired").toBool() && d.value("reachable").toBool()
                && d.value("type") == QLatin1String("desktop")) {
                m_device = d.value("id").toString();
                m_deviceName = d.value("name").toString();
                // Usable now: on at both ends.
                m_features = qdbus_cast<QStringList>(d.value("features"));
            }
        }
        arg.endArray();
    }
    writePeerFile();
    if (m_device != was || m_features != wasFeatures) {
        emit deviceChanged();
        if (!m_device.isEmpty()) {
            qInfo("wild-link-agent: connected to %s", qPrintable(m_deviceName));
            for (Module *m : std::as_const(m_modules)) {
                if (featureOn(m->feature()) && (m_device != was || !wasFeatures.contains(m->feature()))) {
                    m->connected();
                }
            }
        }
    }
}

// Share sheets offer the computer by name while it is connected.
void Agent::writePeerFile()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/wildos";
    const QString path = dir + "/link-peer";
    if (m_device.isEmpty() || !featureOn("share")) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(dir);
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(m_deviceName.toUtf8() + '\n');
        f.commit();
    }
}

void Agent::onDeviceChanged(const QString &)
{
    refresh();
}

bool Agent::featureOn(const QString &feature) const
{
    return !m_device.isEmpty() && m_features.contains(feature);
}

void Agent::onPacket(const QString &type, const QString &device, const QString &body, qlonglong id, bool)
{
    if (device != m_device) {
        return;
    }
    const QJsonObject b = QJsonDocument::fromJson(body.toUtf8()).object();
    for (Module *m : std::as_const(m_modules)) {
        if (!featureOn(m->feature())) {
            continue;
        }
        for (const QString &t : m->types()) {
            if (type == t) {
                m->received(id, type, b);
                return;
            }
        }
    }
}

bool Agent::send(const QString &type, const QJsonObject &body)
{
    if (m_device.isEmpty()) {
        return false;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(SERVICE, PATH, IFACE, "Send");
    msg << m_device << type << compact(body);
    link().call(msg, QDBus::NoBlock);
    return true;
}

bool Agent::sendFile(const QString &type, const QJsonObject &body, const QString &path)
{
    if (m_device.isEmpty()) {
        return false;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(SERVICE, PATH, IFACE, "SendPayload");
    msg << m_device << type << compact(body) << QVariant::fromValue(QDBusUnixFileDescriptor(f.handle())) << qlonglong(f.size());
    // The daemon only takes the file here and serves it when the computer
    // fetches it, so this returns at once.
    const QDBusMessage reply = link().call(msg, QDBus::Block, 10000);
    return reply.type() == QDBusMessage::ReplyMessage;
}

bool Agent::fetchPayload(qint64 packetId, int fd)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(SERVICE, PATH, IFACE, "FetchPayload");
    msg << m_device << qlonglong(packetId) << QVariant::fromValue(QDBusUnixFileDescriptor(fd));
    // The daemon answers once every byte is written; a stall fails there
    // after 60 seconds, so wait a little longer here.
    const QDBusMessage reply = link().call(msg, QDBus::Block, 5 * 60 * 1000);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        qWarning("wild-link-agent: payload %lld: %s", packetId, qPrintable(reply.errorMessage()));
        return false;
    }
    return true;
}

void Agent::SendFiles(const QStringList &paths)
{
    if (!featureOn("share")) {
        return;
    }
    qint64 total = 0;
    for (const QString &p : paths) {
        total += QFileInfo(p).size();
    }
    for (const QString &p : paths) {
        const QFileInfo info(p);
        if (!info.isFile()) {
            continue;
        }
        sendFile("kdeconnect.share.request",
                 {{"filename", info.fileName()}, {"lastModified", info.lastModified().toMSecsSinceEpoch()},
                  {"numberOfFiles", int(paths.size())}, {"totalPayloadSize", total}},
                 p);
    }
}
