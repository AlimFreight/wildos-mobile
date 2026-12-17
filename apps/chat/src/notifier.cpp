#include "notifier.h"

#include "telegram.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDateTime>
#include <QJsonArray>

namespace {
const char *kService = "org.freedesktop.Notifications";
const char *kPath = "/org/freedesktop/Notifications";
QString type(const QJsonObject &o) { return o.value("@type").toString(); }
qint64 i64(const QJsonValue &v) { return v.isString() ? v.toString().toLongLong() : v.toInteger(); }
}

Notifier::Notifier(Telegram *tg, QObject *parent)
    : QObject(parent)
    , m_tg(tg)
{
    connect(tg, &Telegram::notificationsChanged, this, &Notifier::onUpdate);
    auto bus = QDBusConnection::sessionBus();
    bus.connect(kService, kPath, kService, "ActionInvoked", this, SLOT(actionInvoked(uint, QString)));
    bus.connect(kService, kPath, kService, "NotificationReplied", this, SLOT(replied(uint, QString)));
}

void Notifier::onUpdate(const QJsonObject &u)
{
    const QString t = type(u);
    if (t == u"updateActiveNotifications") {
        // Left over from before a restart: show the newest of each group.
        for (const QJsonValue &g : u.value("groups").toArray()) {
            const QJsonObject group = g.toObject();
            const QJsonArray list = group.value("notifications").toArray();
            if (!list.isEmpty()) show(group.value("id").toInt(), i64(group.value("chat_id")), list.last().toObject(), group.value("total_count").toInt());
        }
        return;
    }
    if (t != u"updateNotificationGroup") return;
    const int group = u.value("notification_group_id").toInt();
    const QJsonArray added = u.value("added_notifications").toArray();
    if (u.value("total_count").toInt() == 0) {
        close(group);
    } else if (!added.isEmpty()) {
        show(group, i64(u.value("chat_id")), added.last().toObject(), u.value("total_count").toInt());
    }
}

void Notifier::show(int group, qint64 chatId, const QJsonObject &n, int total)
{
    const QJsonObject nt = n.value("type").toObject();
    if (type(nt) != u"notificationTypeNewMessage") return;
    if (m_active && chatId == m_tg->openChatId()) return;
    const QJsonObject message = nt.value("message").toObject();
    const QString title = m_tg->chatTitle(chatId);
    QString body = nt.value("show_preview").toBool() ? m_tg->preview(message) : tr("New message");
    if (m_tg->chatKind(chatId) == u"group") body = m_tg->senderName(message.value("sender_id").toObject()).section(' ', 0, 0) + ": " + body;
    if (total > 1) body = tr("%n new messages", nullptr, total) + "\n" + body;
    QStringList actions{"default", tr("Open")};
    if (m_tg->canPost(chatId)) actions << "inline-reply" << tr("Reply");
    actions << "read" << tr("Mark as read");
    QVariantMap hints{{"desktop-entry", QStringLiteral(WILD_APP_ID)},
                      {"category", "im.received"},
                      {"x-kde-reply-placeholder-text", tr("Reply to %1").arg(title)}};
    if (n.value("is_silent").toBool()) hints.insert("suppress-sound", true);
    QDBusMessage msg = QDBusMessage::createMethodCall(kService, kPath, kService, "Notify");
    msg << QCoreApplication::applicationName() << m_shown.value(group, 0u) << QStringLiteral(WILD_APP_ID) << title << body
        << actions << hints << -1;
    const QDBusReply<uint> r = QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000);
    if (!r.isValid()) {
        qWarning("chat: cannot show a notification: %s", qPrintable(r.error().message()));
        return;
    }
    m_shown.insert(group, r.value());
    m_chats.insert(r.value(), chatId);
    m_lastMessage.insert(r.value(), i64(message.value("id")));
}

void Notifier::close(int group)
{
    const uint id = m_shown.take(group);
    if (!id) return;
    m_chats.remove(id);
    m_lastMessage.remove(id);
    QDBusMessage msg = QDBusMessage::createMethodCall(kService, kPath, kService, "CloseNotification");
    msg << id;
    QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
}

void Notifier::actionInvoked(uint id, const QString &action)
{
    if (!m_chats.contains(id)) return;
    const qint64 chat = m_chats.value(id);
    if (action == u"default") {
        emit openChat(chat);
    } else if (action == u"read") {
        m_tg->td()->send({{"@type", "viewMessages"}, {"chat_id", chat}, {"message_ids", QJsonArray{m_lastMessage.value(id)}},
                          {"source", QJsonObject{{"@type", "messageSourceNotification"}}}, {"force_read", true}});
    }
}

void Notifier::replied(uint id, const QString &text)
{
    if (!m_chats.contains(id) || text.trimmed().isEmpty()) return;
    const qint64 chat = m_chats.value(id);
    if (m_tg->demo()) {
        m_tg->inject({{"@type", "updateNewMessage"},
                      {"message", QJsonObject{{"@type", "message"}, {"id", QDateTime::currentSecsSinceEpoch()}, {"chat_id", chat},
                                              {"is_outgoing", true}, {"date", QDateTime::currentSecsSinceEpoch()},
                                              {"sender_id", QJsonObject{{"@type", "messageSenderUser"}, {"user_id", m_tg->myId()}}},
                                              {"content", QJsonObject{{"@type", "messageText"}, {"text", QJsonObject{{"text", text.trimmed()}}}}}}}});
        close(m_shown.key(id));
        return;
    }
    const QJsonObject parsed = Td::execute({{"@type", "getTextEntities"}, {"text", text.trimmed()}});
    m_tg->td()->send({{"@type", "sendMessage"}, {"chat_id", chat},
                      {"input_message_content", QJsonObject{{"@type", "inputMessageText"},
                                                            {"text", QJsonObject{{"@type", "formattedText"}, {"text", text.trimmed()},
                                                                                 {"entities", parsed.value("entities")}}}}}});
    // Answering is reading: the conversation is marked read up to there.
    m_tg->td()->send({{"@type", "viewMessages"}, {"chat_id", chat}, {"message_ids", QJsonArray{m_lastMessage.value(id)}},
                      {"source", QJsonObject{{"@type", "messageSourceNotification"}}}, {"force_read", true}});
}
