#include "theme.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QSettings>

namespace {
const char *kPortal = "org.freedesktop.portal.Desktop";
const char *kPath = "/org/freedesktop/portal/desktop";
const char *kIface = "org.freedesktop.portal.Settings";

int unwrap(QVariant v)
{
    while (v.canConvert<QDBusVariant>() && v.userType() == qMetaTypeId<QDBusVariant>()) v = v.value<QDBusVariant>().variant();
    return v.toInt();
}
}

ThemeMode::ThemeMode(QObject *parent)
    : QObject(parent)
{
    m_mode = QSettings(QStringLiteral(WILD_APP_ID), "settings").value("theme/mode", "system").toString();
    auto bus = QDBusConnection::sessionBus();
    QDBusMessage read = QDBusMessage::createMethodCall(kPortal, kPath, kIface, "Read");
    read << QStringLiteral("org.freedesktop.appearance") << QStringLiteral("color-scheme");
    const QDBusMessage r = bus.call(read, QDBus::Block, 1500);
    if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) m_system = unwrap(r.arguments().first());
    bus.connect(kPortal, kPath, kIface, "SettingChanged", this, SLOT(settingChanged(QString, QString, QDBusVariant)));
}

bool ThemeMode::dark() const
{
    if (m_mode == u"light") return false;
    if (m_mode == u"dark") return true;
    return m_system != 2;
}

void ThemeMode::setMode(const QString &mode)
{
    if (mode == m_mode) return;
    m_mode = mode;
    QSettings(QStringLiteral(WILD_APP_ID), "settings").setValue("theme/mode", mode);
    emit changed();
}

void ThemeMode::settingChanged(const QString &ns, const QString &key, const QDBusVariant &value)
{
    if (ns != u"org.freedesktop.appearance" || key != u"color-scheme") return;
    m_system = unwrap(value.variant());
    emit changed();
}
