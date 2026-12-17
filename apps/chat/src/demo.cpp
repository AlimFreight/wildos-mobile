#include "demo.h"

#include "telegram.h"

#include <QDateTime>
#include <QDir>
#include <QImage>
#include <QJsonArray>
#include <QLinearGradient>
#include <QPainter>
#include <QStandardPaths>

#include <cmath>

namespace {

QJsonObject user(qint64 id, const QString &first, const QString &last, const QString &status)
{
    return {{"@type", "updateUser"},
            {"user", QJsonObject{{"@type", "user"}, {"id", id}, {"first_name", first}, {"last_name", last},
                                 {"status", QJsonObject{{"@type", status}}}}}};
}

QJsonObject chat(qint64 id, const QString &title, const QJsonObject &type, qint64 order, bool pinned, int unread,
                 bool archived = false, int muteFor = 0)
{
    return {{"@type", "updateNewChat"},
            {"chat", QJsonObject{{"@type", "chat"}, {"id", id}, {"title", title}, {"type", type}, {"unread_count", unread},
                                 {"last_read_outbox_message_id", 0},
                                 {"notification_settings", QJsonObject{{"mute_for", muteFor}}},
                                 {"permissions", QJsonObject{{"can_send_basic_messages", true}, {"can_send_photos", true}}},
                                 {"positions", QJsonArray{QJsonObject{{"@type", "chatPosition"},
                                                                      {"list", QJsonObject{{"@type", archived ? "chatListArchive" : "chatListMain"}}},
                                                                      {"order", QString::number(order)},
                                                                      {"is_pinned", pinned}}}}}}};
}

qint64 g_id = 100;

QJsonObject text(qint64 chatId, qint64 sender, bool out, const QDateTime &when, const QString &body, qint64 replyTo = 0)
{
    QJsonObject m{{"@type", "message"}, {"id", g_id++}, {"chat_id", chatId}, {"is_outgoing", out}, {"date", when.toSecsSinceEpoch()},
                  {"sender_id", QJsonObject{{"@type", "messageSenderUser"}, {"user_id", sender}}},
                  {"content", QJsonObject{{"@type", "messageText"}, {"text", QJsonObject{{"@type", "formattedText"}, {"text", body}, {"entities", QJsonArray{}}}}}}};
    if (replyTo) m.insert("reply_to", QJsonObject{{"@type", "messageReplyToMessage"}, {"chat_id", chatId}, {"message_id", replyTo}});
    return {{"@type", "updateNewMessage"}, {"message", m}};
}

QJsonObject with(QJsonObject update, const QString &key, const QJsonValue &value)
{
    QJsonObject m = update.value("message").toObject();
    m.insert(key, value);
    update.insert("message", m);
    return update;
}

// A picture for the demo's photo message, drawn rather than shipped.
QString demoPhoto()
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/demo-window-table.jpg";
    if (QFileInfo::exists(path)) return path;
    QDir().mkpath(QFileInfo(path).path());
    QImage img(960, 720, QImage::Format_RGB32);
    QPainter p(&img);
    QLinearGradient sky(0, 0, 0, 720);
    sky.setColorAt(0, QColor("#ffb37a"));
    sky.setColorAt(0.55, QColor("#c58ee0"));
    sky.setColorAt(1, QColor("#2a1f3d"));
    p.fillRect(img.rect(), sky);
    p.setBrush(QColor(255, 236, 200, 200));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(640, 330), 90, 90);
    p.setBrush(QColor("#1d1f21"));
    p.drawRect(0, 520, 960, 200);
    p.end();
    img.save(path, "JPEG", 85);
    return path;
}

}

void loadDemo(Telegram *tg)
{
    const QDateTime today(QDate::currentDate(), QTime(9, 38));
    const QDateTime earlier = today.addDays(-1);
    tg->inject(user(1, "You", "", "userStatusOnline"));
    tg->inject(user(2, "Sam", "", "userStatusOnline"));
    tg->inject(user(3, "Ana", "Reyes", "userStatusRecently"));
    tg->inject(user(4, "Jo", "", "userStatusRecently"));
    tg->inject(user(5, "Maya", "", "userStatusRecently"));
    tg->inject({{"@type", "updateSecretChat"},
                {"secret_chat", QJsonObject{{"id", 7}, {"user_id", 2}, {"state", QJsonObject{{"@type", "secretChatStateReady"}}}}}});
    tg->inject({{"@type", "updateSupergroup"},
                {"supergroup", QJsonObject{{"id", 900}, {"member_count", 6}, {"status", QJsonObject{{"@type", "chatMemberStatusMember"}}}}}});
    tg->inject({{"@type", "updateSupergroup"},
                {"supergroup", QJsonObject{{"id", 901}, {"member_count", 12840}, {"status", QJsonObject{{"@type", "chatMemberStatusMember"}}}}}});

    tg->inject(chat(10, "Sam", {{"@type", "chatTypeSecret"}, {"secret_chat_id", 7}, {"user_id", 2}}, 900, true, 0));
    tg->inject(chat(11, "Ana Reyes", {{"@type", "chatTypePrivate"}, {"user_id", 3}}, 800, false, 2));
    tg->inject(chat(12, "Team catch-up", {{"@type", "chatTypeSupergroup"}, {"supergroup_id", 900}, {"is_channel", false}}, 700, false, 4));
    tg->inject(chat(13, "Jo", {{"@type", "chatTypePrivate"}, {"user_id", 4}}, 600, false, 0));
    tg->inject(chat(14, "Wild OS news", {{"@type", "chatTypeSupergroup"}, {"supergroup_id", 901}, {"is_channel", true}}, 500, false, 1, false, 366 * 86400));
    tg->inject(chat(15, "Saved messages", {{"@type", "chatTypePrivate"}, {"user_id", 1}}, 400, false, 0));
    tg->inject(chat(16, "Maya", {{"@type", "chatTypePrivate"}, {"user_id", 5}}, 300, false, 0, true));

    // Two folders, shown as tabs after "All chats".
    auto folder = [](int id, const QString &name) {
        return QJsonObject{{"id", id}, {"name", QJsonObject{{"text", QJsonObject{{"text", name}}}}}};
    };
    tg->inject({{"@type", "updateChatFolders"}, {"chat_folders", QJsonArray{folder(1, "Personal"), folder(2, "Groups")}}});
    const QList<std::pair<qint64, int>> inFolders = {{10, 1}, {11, 1}, {13, 1}, {15, 1}, {12, 2}, {14, 2}};
    for (const auto &[chatId, folderId] : inFolders) {
        tg->inject({{"@type", "updateChatPosition"}, {"chat_id", chatId},
                    {"position", QJsonObject{{"list", QJsonObject{{"@type", "chatListFolder"}, {"chat_folder_id", folderId}}},
                                             {"order", QString::number(1000 - chatId)}, {"is_pinned", false}}}});
    }

    tg->inject(text(15, 1, true, earlier.addSecs(-3600 * 20), "Gate code 4471"));
    tg->inject(text(16, 5, false, earlier.addDays(-6), "See you at the market"));
    tg->inject(text(14, 0, false, earlier.addSecs(3600), "Wild OS 0.4 is out: a new keyboard, swipe typing and the Store"));
    tg->inject(text(13, 4, false, earlier.addSecs(7000), "Thanks for the photos!"));
    tg->inject(with(text(13, 1, true, earlier.addSecs(7200), ""), "content",
                    QJsonObject{{"@type", "messageText"},
                                {"text", QJsonObject{{"text", "Here is the route: wildos.org/maps"},
                                                     {"entities", QJsonArray{QJsonObject{{"offset", 19}, {"length", 15},
                                                                                         {"type", QJsonObject{{"@type", "textEntityTypeUrl"}}}}}}}}}));

    const qint64 plan = g_id;
    tg->inject(text(12, 3, false, today.addSecs(-3600 * 2), "Lunch on Friday? I can book somewhere central"));
    tg->inject(text(12, 4, false, today.addSecs(-3600 * 2 + 60), "Friday works for me"));
    tg->inject(with(text(12, 2, false, today.addSecs(-3600 * 2 + 120), "Count me in"), "reply_to",
                    QJsonObject{{"@type", "messageReplyToMessage"}, {"chat_id", 12}, {"message_id", plan}}));
    tg->inject(with(text(12, 3, false, today.addSecs(-3600 * 2 + 180), "Booked for 1pm"), "interaction_info",
                    QJsonObject{{"reactions", QJsonObject{{"reactions", QJsonArray{
                        QJsonObject{{"type", QJsonObject{{"@type", "reactionTypeEmoji"}, {"emoji", "\U0001F44D"}}}, {"total_count", 3}, {"is_chosen", true}},
                        QJsonObject{{"type", QJsonObject{{"@type", "reactionTypeEmoji"}, {"emoji", "\U0001F389"}}}, {"total_count", 1}, {"is_chosen", false}}}}}}}));

    tg->inject(text(11, 3, false, today.addSecs(-3600), "Found it, the place with the big windows"));
    QJsonObject photo{{"@type", "messagePhoto"}, {"local_path", demoPhoto()},
                      {"caption", QJsonObject{{"text", "The view from our table"}}}};
    tg->inject(with(text(11, 3, false, today.addSecs(-3500), ""), "content", photo));
    // A voice message's loudness, 100 values of 5 bits as Telegram packs them.
    QByteArray wave(63, 0);
    for (int i = 0; i < 100; i++) {
        const int v = int(6 + 22 * std::abs(std::sin(i * 0.35)) * (i % 7 == 0 ? 0.4 : 1.0));
        const int bit = i * 5;
        wave[bit / 8] = char(uchar(wave[bit / 8]) | ((v << (bit % 8)) & 0xff));
        if (bit % 8 > 3) wave[bit / 8 + 1] = char(uchar(wave[bit / 8 + 1]) | (v >> (8 - bit % 8)));
    }
    QJsonObject voice{{"@type", "messageVoiceNote"}, {"is_listened", false},
                      {"voice_note", QJsonObject{{"duration", 14}, {"waveform", QString::fromLatin1(wave.toBase64())}}}};
    tg->inject(with(text(11, 3, false, today.addSecs(-3400), ""), "content", voice));

    tg->inject(text(10, 1, true, today, "Are we still on for lunch?"));
    tg->inject(text(10, 2, false, today.addSecs(60), "Yes! Running ten minutes late, save me a seat"));
    tg->inject(text(10, 1, true, today.addSecs(120), "No rush. Window table"));
    tg->inject({{"@type", "updateChatAction"}, {"chat_id", 10}, {"sender_id", QJsonObject{{"@type", "messageSenderUser"}, {"user_id", 2}}},
                {"action", QJsonObject{{"@type", "chatActionTyping"}}}});
    tg->inject({{"@type", "updateUnreadChatCount"}, {"chat_list", QJsonObject{{"@type", "chatListMain"}}}, {"unread_unmuted_count", 2}});
    tg->inject({{"@type", "updateUnreadChatCount"}, {"chat_list", QJsonObject{{"@type", "chatListArchive"}}}, {"unread_count", 0}});
}

void demoNotification(Telegram *tg)
{
    QJsonObject message = text(11, 3, false, QDateTime::currentDateTime(), "Are you nearly there? They are asking about the table").value("message").toObject();
    tg->inject({{"@type", "updateNewMessage"}, {"message", message}});
    tg->inject({{"@type", "updateNotificationGroup"}, {"notification_group_id", 1}, {"chat_id", 11}, {"total_count", 1},
                {"added_notifications", QJsonArray{QJsonObject{{"id", 1}, {"is_silent", false},
                                                               {"type", QJsonObject{{"@type", "notificationTypeNewMessage"},
                                                                                    {"message", message}, {"show_preview", true}}}}}},
                {"removed_notification_ids", QJsonArray{}}});
}
