#include "dispatch.h"
#include "dbustypes.h"
#include "session.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusVariant>
#include <QProcess>
#include <QUrl>

namespace {
const QString NOTIFICATIONS = QStringLiteral("org.freedesktop.Notifications");
const QString NOTIFICATIONS_PATH = QStringLiteral("/org/freedesktop/Notifications");
const QString OWN_ID = QStringLiteral("org.wildos.Nfc");

const QString NM = QStringLiteral("org.freedesktop.NetworkManager");
const QString NM_PATH = QStringLiteral("/org/freedesktop/NetworkManager");
const QString NM_SETTINGS = QStringLiteral("org.freedesktop.NetworkManager.Settings");
const QString NM_SETTINGS_PATH = QStringLiteral("/org/freedesktop/NetworkManager/Settings");
const QString NM_DEVICE = QStringLiteral("org.freedesktop.NetworkManager.Device");
constexpr uint NM_DEVICE_TYPE_WIFI = 2;

const QString PIM = QStringLiteral("org.wildos.Pim");
const QString PIM_PATH = QStringLiteral("/org/wildos/Pim");
const QString PIM_CONTACTS = QStringLiteral("org.wildos.Pim.Contacts");

// One tag is reported up to three times within a few hundred milliseconds;
// a second tap after this long is a new tap and shows again.
constexpr qint64 RepeatMs = 3000;
constexpr int MaxBodyChars = 400;

QString shorten(const QString &s)
{
    return s.size() > MaxBodyChars ? s.left(MaxBodyChars - 1) + QChar(0x2026) : s;
}

QVariant nmProperty(const QString &path, const QString &iface, const QString &name)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(NM, path, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                      QStringLiteral("Get"));
    msg << iface << name;
    const QDBusReply<QDBusVariant> reply = QDBusConnection::systemBus().call(msg, QDBus::Block, 3000);
    return reply.isValid() ? reply.value().variant() : QVariant();
}
} // namespace

Dispatcher::Dispatcher(Session *session, QObject *parent)
    : QObject(parent)
    , m_session(session)
{
    qDBusRegisterMetaType<InterfaceMap>();
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(NOTIFICATIONS, NOTIFICATIONS_PATH, NOTIFICATIONS, QStringLiteral("ActionInvoked"), this,
                SLOT(onAction(uint, QString)));
    bus.connect(NOTIFICATIONS, NOTIFICATIONS_PATH, NOTIFICATIONS, QStringLiteral("NotificationClosed"), this,
                SLOT(onClosed(uint, uint)));
}

void Dispatcher::handle(const ndef::Action &a)
{
    if (a.kind == ndef::Kind::None) {
        qInfo("wildos-nfc: a tag with nothing to act on");
        return;
    }
    if (!m_session->unlocked() || !m_session->screenOn()) {
        qInfo("wildos-nfc: a tag while locked, left alone");
        return;
    }
    const QString key = a.key();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (key == m_lastKey && m_lastAt.isValid() && m_lastAt.msecsTo(now) < RepeatMs) {
        return;
    }
    m_lastKey = key;
    m_lastAt = now;

    QString summary, body;
    QStringList actions;
    switch (a.kind) {
    case ndef::Kind::Web: {
        const QString host = QUrl(a.uri).host();
        summary = tr("Open %1?").arg(host.startsWith(QLatin1String("www.")) ? host.mid(4) : host);
        body = a.title.isEmpty() ? a.uri : a.title + QLatin1Char('\n') + a.uri;
        actions = {QStringLiteral("default"), QString(), QStringLiteral("open"), tr("Open")};
        break;
    }
    case ndef::Kind::Phone:
        summary = tr("Call %1?").arg(a.text);
        body = a.title;
        actions = {QStringLiteral("default"), QString(), QStringLiteral("open"), tr("Call")};
        break;
    case ndef::Kind::Sms:
        summary = tr("Text %1?").arg(a.text);
        body = a.title;
        actions = {QStringLiteral("default"), QString(), QStringLiteral("open"), tr("Text")};
        break;
    case ndef::Kind::Mail:
        summary = tr("Email %1?").arg(a.text);
        body = a.title;
        actions = {QStringLiteral("default"), QString(), QStringLiteral("open"), tr("Email")};
        break;
    case ndef::Kind::Geo:
        summary = a.title.isEmpty() ? tr("Open this place on a map?") : tr("Open %1 on a map?").arg(a.title);
        body = a.text;
        actions = {QStringLiteral("default"), QString(), QStringLiteral("open"), tr("Open")};
        break;
    case ndef::Kind::Text:
        summary = tr("Text on an NFC tag");
        body = shorten(a.text);
        actions = {QStringLiteral("copy"), tr("Copy")};
        break;
    case ndef::Kind::Wifi:
        if (a.wifi.supported) {
            summary = tr("Join %1?").arg(a.wifi.ssid);
            body = a.wifi.open ? tr("Open network, no password") : tr("The password is on the tag");
            actions = {QStringLiteral("join"), tr("Join")};
        } else {
            summary = tr("Wi-Fi network %1").arg(a.wifi.ssid);
            body = tr("This network needs more than a password. Join it in Settings, Internet.");
            if (!a.wifi.key.isEmpty()) {
                actions = {QStringLiteral("copy"), tr("Copy password")};
            }
        }
        break;
    case ndef::Kind::Contact: {
        summary = a.contact.name.isEmpty() ? (a.contact.phone.isEmpty() ? a.contact.email : a.contact.phone)
                                           : a.contact.name;
        QStringList lines;
        if (!a.contact.name.isEmpty() && !a.contact.phone.isEmpty()) {
            lines << a.contact.phone;
        }
        if (!a.contact.email.isEmpty() && summary != a.contact.email) {
            lines << a.contact.email;
        }
        body = lines.join(QLatin1Char('\n'));
        actions = {QStringLiteral("save"), tr("Save to contacts")};
        break;
    }
    case ndef::Kind::None:
        return;
    }
    qInfo("wildos-nfc: tag read, %s", qPrintable(key.section(QLatin1Char(':'), 0, 0)));
    if (m_current) {
        m_pending.remove(m_current);
    }
    m_current = notify(summary, body, actions);
    if (m_current) {
        m_pending.insert(m_current, a);
    }
}

uint Dispatcher::notify(const QString &summary, const QString &body, const QStringList &actions)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(NOTIFICATIONS, NOTIFICATIONS_PATH, NOTIFICATIONS,
                                                      QStringLiteral("Notify"));
    msg << tr("NFC") << m_current << QString() << summary << body << actions
        << QVariantMap{{QStringLiteral("desktop-entry"), OWN_ID}} << -1;
    const QDBusReply<uint> reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000);
    return reply.isValid() ? reply.value() : 0;
}

void Dispatcher::onAction(uint id, const QString &key)
{
    if (!m_pending.contains(id)) {
        return;
    }
    if (!m_session->unlocked()) {
        // The shade on the lock screen: nothing happens until the phone is
        // open, and the notification stays for then.
        return;
    }
    const ndef::Action a = m_pending.take(id);
    if (id == m_current) {
        m_current = 0;
    }
    if (key == QLatin1String("open") || key == QLatin1String("default")) {
        if (!a.uri.isEmpty()) {
            open(a.uri);
        }
    } else if (key == QLatin1String("copy")) {
        copy(a.kind == ndef::Kind::Wifi ? a.wifi.key : a.text);
    } else if (key == QLatin1String("join") && a.kind == ndef::Kind::Wifi && a.wifi.supported) {
        joinWifi(a.wifi);
    } else if (key == QLatin1String("save") && a.kind == ndef::Kind::Contact) {
        saveContact(a);
    }
}

void Dispatcher::onClosed(uint id, uint)
{
    m_pending.remove(id);
    if (id == m_current) {
        m_current = 0;
    }
}

void Dispatcher::launch(const QStringList &command)
{
    // In a scope of its own under app.slice, not this service's cgroup, so
    // a restart of wildos-nfc never takes the browser or dialer with it.
    QStringList args = {QStringLiteral("--user"), QStringLiteral("--scope"), QStringLiteral("--collect"),
                        QStringLiteral("--quiet"), QStringLiteral("--slice=app.slice"), QStringLiteral("--")};
    args << command;
    if (!QProcess::startDetached(QStringLiteral("systemd-run"), args)) {
        QProcess::startDetached(command.first(), command.mid(1));
    }
}

void Dispatcher::open(const QString &uri)
{
    // The default app for the scheme, as Settings' Default apps sets it:
    // Browser for links, Phone for tel: (the number goes in the dialer, it
    // does not ring out by itself).
    launch({QStringLiteral("gio"), QStringLiteral("open"), uri});
}

void Dispatcher::copy(const QString &text)
{
    if (text.isEmpty()) {
        return;
    }
    // wl-copy keeps serving the text after this returns (it forks), through
    // the compositor's data control, which needs no focused window. The
    // text goes in on stdin, never on a command line others can read.
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, p, &QObject::deleteLater);
    connect(p, &QProcess::errorOccurred, p, [p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            qWarning("wildos-nfc: wl-copy did not start");
            p->deleteLater();
        }
    });
    p->start(QStringLiteral("wl-copy"), {});
    p->write(text.toUtf8());
    p->closeWriteChannel();
}

void Dispatcher::joinWifi(const ndef::Wifi &wifi)
{
    QDBusConnection bus = QDBusConnection::systemBus();
    QString device;
    const QDBusReply<QList<QDBusObjectPath>> devices =
        bus.call(QDBusMessage::createMethodCall(NM, NM_PATH, NM, QStringLiteral("GetDevices")), QDBus::Block, 3000);
    if (devices.isValid()) {
        for (const QDBusObjectPath &d : devices.value()) {
            if (nmProperty(d.path(), NM_DEVICE, QStringLiteral("DeviceType")).toUInt() == NM_DEVICE_TYPE_WIFI) {
                device = d.path();
                break;
            }
        }
    }
    if (device.isEmpty()) {
        notify(tr("Couldn't join %1").arg(wifi.ssid), tr("Wi-Fi is not available"), {});
        return;
    }
    // A saved network of the same name is replaced, as Settings does when a
    // new password is typed, so the tag's password is the one used.
    const QDBusReply<QList<QDBusObjectPath>> saved = bus.call(
        QDBusMessage::createMethodCall(NM, NM_SETTINGS_PATH, NM_SETTINGS, QStringLiteral("ListConnections")),
        QDBus::Block, 3000);
    if (saved.isValid()) {
        for (const QDBusObjectPath &c : saved.value()) {
            const QString iface = NM_SETTINGS + QStringLiteral(".Connection");
            const QDBusReply<InterfaceMap> s =
                bus.call(QDBusMessage::createMethodCall(NM, c.path(), iface, QStringLiteral("GetSettings")),
                         QDBus::Block, 3000);
            if (s.isValid()
                && s.value().value(QStringLiteral("802-11-wireless")).value(QStringLiteral("ssid")).toByteArray()
                    == wifi.ssid.toUtf8()) {
                bus.call(QDBusMessage::createMethodCall(NM, c.path(), iface, QStringLiteral("Delete")), QDBus::Block,
                         3000);
            }
        }
    }
    addWifi(wifi, device);
}

void Dispatcher::addWifi(const ndef::Wifi &wifi, const QString &device)
{
    InterfaceMap s;
    s[QStringLiteral("connection")] = QVariantMap{{QStringLiteral("type"), QStringLiteral("802-11-wireless")},
                                                  {QStringLiteral("id"), wifi.ssid}};
    QVariantMap wireless{{QStringLiteral("ssid"), wifi.ssid.toUtf8()},
                         {QStringLiteral("mode"), QStringLiteral("infrastructure")}};
    if (wifi.hidden) {
        wireless[QStringLiteral("hidden")] = true;
    }
    s[QStringLiteral("802-11-wireless")] = wireless;
    if (!wifi.open) {
        s[QStringLiteral("802-11-wireless-security")] =
            QVariantMap{{QStringLiteral("key-mgmt"), QStringLiteral("wpa-psk")}, {QStringLiteral("psk"), wifi.key}};
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(NM, NM_PATH, NM, QStringLiteral("AddAndActivateConnection"));
    msg << QVariant::fromValue(s) << QVariant::fromValue(QDBusObjectPath(device))
        << QVariant::fromValue(QDBusObjectPath(QStringLiteral("/")));
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, 30000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, ssid = wifi.ssid](QDBusPendingCallWatcher *w) {
        if (w->isError()) {
            qWarning("wildos-nfc: joining Wi-Fi: %s", qPrintable(w->error().message()));
            notify(tr("Couldn't join %1").arg(ssid), w->error().message(), {});
        } else {
            qInfo("wildos-nfc: joining Wi-Fi from a tag");
        }
        w->deleteLater();
    });
}

void Dispatcher::saveContact(const ndef::Action &a)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(PIM, PIM_PATH, PIM_CONTACTS, QStringLiteral("ImportVCard"));
    msg << a.vcard << QString();
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 10000), this);
    const QString name = a.contact.name.isEmpty() ? a.contact.phone : a.contact.name;
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, name](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QStringList> reply = *w;
        w->deleteLater();
        if (!reply.isValid() || reply.value().isEmpty()) {
            qWarning("wildos-nfc: saving a contact: %s", qPrintable(reply.error().message()));
            notify(tr("Couldn't save %1").arg(name), tr("Contacts could not read the card on the tag"), {});
            return;
        }
        launch({QStringLiteral("wild-contacts"), QStringLiteral("--contact"), reply.value().first()});
    });
}
