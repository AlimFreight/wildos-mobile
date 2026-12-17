#include "emergencyalerts.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDBusArgument>
#include <QSettings>

static const char *MM = "org.freedesktop.ModemManager1";
static const char *MM_PATH = "/org/freedesktop/ModemManager1";
static const char *CB = "org.freedesktop.ModemManager1.Modem.CellBroadcast";
static const char *CBM = "org.freedesktop.ModemManager1.Cbm";

EmergencyAlerts::EmergencyAlerts(QObject *parent)
    : QObject(parent)
{
    auto sys = QDBusConnection::systemBus();
    // Empty paths match every modem.
    sys.connect(MM, QString(), CB, "Added", this, SLOT(cbmAdded(QDBusObjectPath)));
    sys.connect(MM, MM_PATH, "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", this, SLOT(modemsChanged()));
    watchModems();
}

void EmergencyAlerts::modemsChanged()
{
    watchModems();
}

// Messages already on the modem when the shell starts are not shown again:
// they were seen, or were too old to matter by now.
void EmergencyAlerts::watchModems()
{
    QDBusMessage call = QDBusMessage::createMethodCall(MM, MM_PATH, "org.freedesktop.DBus.ObjectManager", "GetManagedObjects");
    const QDBusMessage reply = QDBusConnection::systemBus().call(call, QDBus::Block, 3000);
    if (reply.type() != QDBusMessage::ReplyMessage) {
        return;
    }
    const QDBusArgument arg = reply.arguments().value(0).value<QDBusArgument>();
    arg.beginMap();
    while (!arg.atEnd()) {
        QDBusObjectPath modem;
        arg.beginMapEntry();
        arg >> modem;
        arg.endMapEntry();
        QDBusInterface cb(MM, modem.path(), CB, QDBusConnection::systemBus());
        const QDBusReply<QList<QDBusObjectPath>> list = cb.call("List");
        if (list.isValid()) {
            for (const QDBusObjectPath &p : list.value()) {
                m_seen.insert(p.path());
            }
        }
    }
    arg.endMap();
}

void EmergencyAlerts::cbmAdded(const QDBusObjectPath &path)
{
    if (m_seen.contains(path.path())) {
        return;
    }
    m_seen.insert(path.path());
    show(path.path());
}

void EmergencyAlerts::show(const QString &path)
{
    QDBusInterface cbm(MM, path, CBM, QDBusConnection::systemBus());
    const QString text = cbm.property("Text").toString().trimmed();
    const uint channel = cbm.property("Channel").toUInt();
    if (text.isEmpty()) {
        return;
    }
    // 3GPP TS 23.041 identifiers, as wild-mobile sets them: the national
    // level first (it cannot be turned off), then extreme, severe, AMBER and
    // tests; the second range is the same kinds in the additional language.
    const uint c = channel >= 4383 && channel <= 4395 ? channel - 13 : channel;
    QString title, level;
    if (c == 4370) {
        title = tr("National alert");
        level = "national";
    } else if (c >= 4371 && c <= 4372) {
        title = tr("Extreme alert");
        level = "extreme";
    } else if (c >= 4373 && c <= 4378) {
        title = tr("Severe alert");
        level = "severe";
    } else if (c == 4379) {
        title = tr("AMBER alert");
        level = "amber";
    } else if (c >= 4380 && c <= 4382) {
        title = tr("Test alert");
        level = "test";
    } else {
        title = tr("Emergency alert");
        level = "other";
    }
    const QVariantMap alert{{"title", title}, {"text", text}, {"level", level}};
    if (!m_current.isEmpty()) {
        m_queue << alert;
        return;
    }
    m_current = alert;
    alertSound(true);
    emit changed();
}

void EmergencyAlerts::dismiss()
{
    alertSound(false);
    m_current.clear();
    if (!m_queue.isEmpty()) {
        m_current = m_queue.takeFirst();
        alertSound(true);
    }
    emit changed();
}

// The alert tone for ten seconds (Android's length), and the vibration when
// Settings > Emergency alerts > Vibration is on (alerts/vibrate in
// mobile.conf, beside the channel choices).
void EmergencyAlerts::alertSound(bool on)
{
    if (m_tone) {
        m_tone->kill();
    }
    auto bus = QDBusConnection::sessionBus();
    if (m_vibration) {
        QDBusMessage m = QDBusMessage::createMethodCall("org.sigxcpu.Feedback", "/org/sigxcpu/Feedback",
                                                        "org.sigxcpu.Feedback", "EndFeedback");
        m << m_vibration;
        bus.call(m, QDBus::NoBlock);
        m_vibration = 0;
    }
    if (!on) {
        return;
    }
    m_tone = new QProcess(this);
    connect(m_tone, &QProcess::finished, m_tone, &QObject::deleteLater);
    m_tone->start("timeout", {"10", "sh", "-c",
                              "while pw-play --media-role=Alarm /usr/share/sounds/wildos/stereo/wildos-alert.wav; do :; done"});
    if (QSettings(QStringLiteral("wildos"), QStringLiteral("mobile")).value("alerts/vibrate", true).toBool()) {
        QDBusMessage m = QDBusMessage::createMethodCall("org.sigxcpu.Feedback", "/org/sigxcpu/Feedback",
                                                        "org.sigxcpu.Feedback", "TriggerFeedback");
        m << QStringLiteral("org.wildos.Shell") << QStringLiteral("alarm-clock-elapsed")
          << QVariantMap{{"profile", "quiet"}} << 10000;
        const QDBusMessage r = bus.call(m, QDBus::Block, 2000);
        m_vibration = r.arguments().isEmpty() ? 0 : r.arguments().first().toUInt();
    }
}
