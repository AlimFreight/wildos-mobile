#include "notifier.h"

#include "app.h"
#include "branding.h"
#include "engine.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QWindow>

namespace {
const char *SERVICE = "org.freedesktop.Notifications";
const char *PATH = "/org/freedesktop/Notifications";
} // namespace

Notifier::Notifier(QObject *parent) : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(SERVICE, PATH, SERVICE, "NotificationClosed", this, SLOT(onClosed(uint, uint)));
    bus.connect(SERVICE, PATH, SERVICE, "ActionInvoked", this, SLOT(onAction(uint, QString)));
    bus.connect(SERVICE, PATH, SERVICE, "NotificationReplied", this, SLOT(onReplied(uint, QString)));
    connect(SignalEngine::instance(), &SignalEngine::message, this, &Notifier::onMessage);
    connect(Shell::instance(), &Shell::visibleThreadChanged, this,
            [this] { withdraw(Shell::instance()->visibleThread()); });
}

void Notifier::onMessage(const QVariantMap &m)
{
    if (m.value("outgoing").toBool() || m.value("deleted").toBool()) {
        return;
    }
    // Only what arrives live; the backlog fetched at start was already
    // seen or will show as unread in the list.
    if (!SignalEngine::instance()->synced()) {
        return;
    }
    const QString thread = m.value("thread").toString();
    const bool onScreen = Shell::instance()->visibleThread() == thread && qGuiApp && qGuiApp->focusWindow() != nullptr;
    if (onScreen) {
        return;
    }

    Prefs prefs;
    QString title = tr("New message");
    QString body;
    if (prefs.notificationContent()) {
        title = m_titles.value(thread, title);
        body = m.value("body").toString();
        if (body.isEmpty() && !m.value("attachments").toList().isEmpty()) {
            body = tr("Attachment");
        }
    }

    QDBusMessage call = QDBusMessage::createMethodCall(SERVICE, PATH, SERVICE, "Notify");
    const QVariantMap hints{{"category", "im.received"},
                            {"desktop-entry", QStringLiteral(ZIGNAL_APP_ID)},
                            {"x-kde-reply-placeholder-text", tr("Reply")}};
    call << QStringLiteral(ZIGNAL_APP_NAME) << m_byThread.value(thread, 0u) << QStringLiteral(ZIGNAL_APP_ID)
         << title << body << QStringList{"default", tr("Open"), "inline-reply", tr("Reply")} << hints << -1;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, thread] {
        w->deleteLater();
        QDBusPendingReply<uint> r = *w;
        if (!r.isError()) {
            m_byThread.insert(thread, r.value());
            m_threadById.insert(r.value(), thread);
        }
    });

    // Titles come from the thread list; ask once so the next one has it.
    if (!m_titles.contains(thread)) {
        SignalEngine::instance()->call({{"op", "threads"}}, [this](const QVariantMap &reply) {
            for (const QVariant &t : reply.value("threads").toList()) {
                const QVariantMap tm = t.toMap();
                m_titles.insert(tm.value("id").toString(), tm.value("title").toString());
            }
        });
    }
}

void Notifier::withdraw(const QString &thread)
{
    const uint id = m_byThread.take(thread);
    if (id) {
        m_threadById.remove(id);
        QDBusMessage call = QDBusMessage::createMethodCall(SERVICE, PATH, SERVICE, "CloseNotification");
        call << id;
        QDBusConnection::sessionBus().asyncCall(call);
    }
}

void Notifier::onClosed(uint id, uint)
{
    const QString thread = m_threadById.take(id);
    if (!thread.isEmpty()) {
        m_byThread.remove(thread);
    }
}

void Notifier::onAction(uint id, const QString &action)
{
    const QString thread = m_threadById.value(id);
    if (!thread.isEmpty() && action == u"default") {
        Shell::instance()->requestThread(thread);
    }
}

void Notifier::onReplied(uint id, const QString &text)
{
    const QString thread = m_threadById.value(id);
    if (thread.isEmpty() || text.trimmed().isEmpty()) {
        return;
    }
    SignalEngine::instance()->call({{"op", "send"}, {"thread", thread}, {"body", text}},
                                      [](const QVariantMap &) {});
}
