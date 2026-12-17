#include "keyboardstate.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

static const QString kService = "org.wildos.Keyboard";
static const QString kPath = "/org/wildos/Keyboard";
static const QString kProps = "org.freedesktop.DBus.Properties";

KeyboardState::KeyboardState(QObject *parent)
    : QObject(parent)
    , m_watcher(kService, QDBusConnection::sessionBus(),
                QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration)
{
    QDBusConnection::sessionBus().connect(kService, kPath, kProps, "PropertiesChanged", this,
                                          SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));
    connect(&m_watcher, &QDBusServiceWatcher::serviceRegistered, this, &KeyboardState::fetch);
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        merge({{"Visible", false}});
    });
    fetch();
}

void KeyboardState::hide()
{
    if (!m_visible) {
        return;
    }
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("sm.puri.OSK0"), QStringLiteral("/sm/puri/OSK0"),
                                              QStringLiteral("sm.puri.OSK0"), QStringLiteral("SetVisible"));
    msg << false;
    QDBusConnection::sessionBus().asyncCall(msg);
}

void KeyboardState::fetch()
{
    auto msg = QDBusMessage::createMethodCall(kService, kPath, kProps, "GetAll");
    msg << kService;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QVariantMap> reply = *w;
        if (!reply.isError()) {
            merge(reply.value());
        }
        w->deleteLater();
    });
}

void KeyboardState::onPropertiesChanged(const QString &iface, const QVariantMap &changed,
                                        const QStringList &invalidated)
{
    if (iface != kService) {
        return;
    }
    merge(changed);
    if (!invalidated.isEmpty()) {
        fetch();
    }
}

void KeyboardState::merge(const QVariantMap &props)
{
    const bool visible = props.value("Visible", m_visible).toBool();
    const int height = props.value("Height", m_height).toInt();
    if (visible != m_visible || height != m_height) {
        m_visible = visible;
        m_height = height;
        emit changed();
    }
}
