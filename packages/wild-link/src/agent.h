// wild-link-agent: the phone's side of the phone link, in the person's
// session. The wildos-link daemon (a system service) does discovery,
// pairing, keys and the encrypted link; this agent is every feature module
// that needs the session: notifications, texts, calls, clipboard, files,
// hotspot, find my phone, media and battery (docs/phone-link.md). It talks
// to the daemon over org.wildos.Link and to the phone's own services, and
// to nothing else: it opens no sockets of its own.
#pragma once

#include <QDBusConnection>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

class Agent;

// One feature module. type() prefixes route packets to it; feature() is
// the switch it lives behind (Protocol v1's module names).
class Module : public QObject
{
    Q_OBJECT
public:
    explicit Module(Agent *agent);
    virtual QString feature() const = 0;
    virtual QStringList types() const = 0;
    virtual void received(qint64 id, const QString &type, const QJsonObject &body) = 0;
    // The computer connected (or this module was switched on): send what
    // it should know straight away.
    virtual void connected() {}

protected:
    Agent *agent() const { return m_agent; }

private:
    Agent *m_agent;
};

class Agent : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.LinkAgent")
public:
    explicit Agent(QObject *parent = nullptr);
    void add(Module *module);
    bool start();

    QDBusConnection link() const;
    // The paired computer: empty until one is paired and connected.
    QString device() const { return m_device; }
    QString deviceName() const { return m_deviceName; }
    bool connected() const { return !m_device.isEmpty(); }
    bool featureOn(const QString &feature) const;

    // Sends when connected and the feature is on; false otherwise.
    bool send(const QString &type, const QJsonObject &body);
    bool sendFile(const QString &type, const QJsonObject &body, const QString &path);
    // Has the daemon write a received packet's payload into fd; waits.
    bool fetchPayload(qint64 packetId, int fd);

public slots:
    // For share targets (wild-link-agent --send FILE...) and apps.
    Q_SCRIPTABLE void SendFiles(const QStringList &paths);
    Q_SCRIPTABLE QString DeviceName() { return m_deviceName; }

signals:
    void deviceChanged();

private slots:
    void onPacket(const QString &type, const QString &device, const QString &body, qlonglong packetId, bool hasPayload);
    void onDeviceChanged(const QString &device);

private:
    void refresh();
    void writePeerFile();

    QList<Module *> m_modules;
    QString m_device;
    QString m_deviceName;
    QStringList m_features;
};
