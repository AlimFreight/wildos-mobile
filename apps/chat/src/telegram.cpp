#include "telegram.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QLocale>
#include <QRegularExpression>
#include <QStandardPaths>

#ifndef WILD_CHAT_API_ID
#define WILD_CHAT_API_ID 0
#endif
#ifndef WILD_CHAT_API_HASH
#define WILD_CHAT_API_HASH ""
#endif
#ifndef WILD_CHAT_TEST_DC
#define WILD_CHAT_TEST_DC 0
#endif

namespace {

QString type(const QJsonObject &o) { return o.value("@type").toString(); }
qint64 i64(const QJsonValue &v) { return v.isString() ? v.toString().toLongLong() : v.toInteger(); }

// TDLib's error messages are for developers; these are for people.
QString friendly(const QJsonObject &e)
{
    const QString m = e.value("message").toString();
    if (m.contains("PHONE_NUMBER_INVALID")) return QObject::tr("That number does not look right. Include the country code.");
    if (m.contains("PHONE_NUMBER_BANNED")) return QObject::tr("Telegram does not allow this number to sign in.");
    if (m.contains("PHONE_CODE_INVALID")) return QObject::tr("That code is not right. Check it and try again.");
    if (m.contains("PHONE_CODE_EXPIRED")) return QObject::tr("That code has expired. Ask for a new one.");
    if (m.contains("PASSWORD_HASH_INVALID")) return QObject::tr("That password is not right.");
    if (m.contains("FLOOD_WAIT") || e.value("code").toInt() == 429) return QObject::tr("Too many tries. Wait a while, then try again.");
    if (m.contains("API_ID_INVALID")) return QObject::tr("This build's Telegram API key was refused.");
    if (e.value("code").toInt() == 500 || m.contains("network", Qt::CaseInsensitive)) return QObject::tr("Could not reach Telegram. Check the connection.");
    return m;
}

}

Telegram::Telegram(bool demo, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
    , m_testDc(WILD_CHAT_TEST_DC != 0)
{
    m_authState = demo ? QStringLiteral("ready") : configured() ? QStringLiteral("starting") : QStringLiteral("unconfigured");
    if (demo) {
        m_myId = 1;
        m_connection = QStringLiteral("ready");
    }
    connect(&m_td, &Td::update, this, &Telegram::handleUpdate);
}

bool Telegram::configured() const
{
    return WILD_CHAT_API_ID > 0 && QByteArray(WILD_CHAT_API_HASH).size() == 32;
}

void Telegram::start()
{
    if (m_demo || !configured()) {
        return;
    }
    m_td.start();
    // The first request wakes TDLib; its first update asks for parameters.
    m_td.send({{"@type", "getOption"}, {"name", "version"}});
}

void Telegram::sendParameters()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(base + "/tdlib");
    QJsonObject p{{"@type", "setTdlibParameters"},
                  {"use_test_dc", m_testDc},
                  {"database_directory", base + "/tdlib"},
                  {"files_directory", base + "/tdlib"},
                  // The phone's storage is encrypted as a whole (LUKS2); a
                  // key kept beside the database would add nothing.
                  {"database_encryption_key", ""},
                  {"use_file_database", true},
                  {"use_chat_info_database", true},
                  {"use_message_database", true},
                  {"use_secret_chats", true},
                  {"api_id", WILD_CHAT_API_ID},
                  {"api_hash", QStringLiteral(WILD_CHAT_API_HASH)},
                  {"system_language_code", QLocale().name().left(2)},
                  {"device_model", QStringLiteral("Wild OS phone")},
                  {"system_version", QStringLiteral("Wild OS")},
                  {"application_version", QCoreApplication::applicationVersion()}};
    m_td.send(p, [this](const QJsonObject &r) {
        if (type(r) == u"error") setError(friendly(r));
    });
}

void Telegram::request(const QJsonObject &req)
{
    setBusy(true);
    setError({});
    m_td.send(req, [this](const QJsonObject &r) {
        setBusy(false);
        if (type(r) == u"error") setError(friendly(r));
    });
}

void Telegram::submitPhone(const QString &phone)
{
    QString p = phone;
    p.remove(QRegularExpression("[^0-9+]"));
    m_phone = p;
    request({{"@type", "setAuthenticationPhoneNumber"},
             {"phone_number", p},
             {"settings", QJsonObject{{"@type", "phoneNumberAuthenticationSettings"},
                                      {"allow_flash_call", false},
                                      {"allow_missed_call", false},
                                      {"is_current_phone_number", false}}}});
}

void Telegram::submitCode(const QString &code) { request({{"@type", "checkAuthenticationCode"}, {"code", code.trimmed()}}); }
void Telegram::submitPassword(const QString &password) { request({{"@type", "checkAuthenticationPassword"}, {"password", password}}); }
void Telegram::submitName(const QString &first, const QString &last)
{
    request({{"@type", "registerUser"}, {"first_name", first.trimmed()}, {"last_name", last.trimmed()}, {"disable_notification", false}});
}
void Telegram::resendCode() { request({{"@type", "resendAuthenticationCode"}}); }
void Telegram::restartSignIn()
{
    m_phone.clear();
    request({{"@type", "logOut"}});
}
void Telegram::logOut() { request({{"@type", "logOut"}}); }
void Telegram::clearError() { setError({}); }

void Telegram::close(std::function<void()> done)
{
    if (!m_td.started() || m_authState == u"closed") {
        done();
        return;
    }
    m_closed = std::move(done);
    m_td.send({{"@type", "close"}});
}

void Telegram::setError(const QString &e)
{
    if (e != m_error) {
        m_error = e;
        emit errorChanged();
    }
}

void Telegram::setBusy(bool b)
{
    if (b != m_busy) {
        m_busy = b;
        emit busyChanged();
    }
}

void Telegram::setOpenChatId(qint64 id)
{
    if (id == m_openChat) return;
    if (m_openChat && !m_demo) m_td.send({{"@type", "closeChat"}, {"chat_id", m_openChat}});
    m_openChat = id;
    if (id && !m_demo) m_td.send({{"@type", "openChat"}, {"chat_id", id}});
    emit openChatIdChanged();
}

void Telegram::handleAuth(const QJsonObject &state)
{
    const QString t = type(state);
    QString next;
    if (t == u"authorizationStateWaitTdlibParameters") {
        next = "starting";
        sendParameters();
    } else if (t == u"authorizationStateWaitPhoneNumber") {
        next = "phone";
    } else if (t == u"authorizationStateWaitCode") {
        next = "code";
        const QJsonObject info = state.value("code_info").toObject();
        const QJsonObject ct = info.value("type").toObject();
        const QString ctt = type(ct);
        m_phone = info.value("phone_number").toString();
        m_codeLength = ct.value("length").toInt();
        if (ctt == u"authenticationCodeTypeTelegramMessage") m_codeHint = tr("Telegram sent the code to your other devices, as a message from Telegram.");
        else if (ctt == u"authenticationCodeTypeSms") m_codeHint = tr("We sent a code by text message to %1.").arg(m_phone);
        else if (ctt == u"authenticationCodeTypeCall") m_codeHint = tr("Telegram is calling %1 to tell you the code.").arg(m_phone);
        else if (ctt == u"authenticationCodeTypeFragment") m_codeHint = tr("The code is on fragment.com, for this anonymous number.");
        else m_codeHint = tr("Enter the code Telegram sent to %1.").arg(m_phone);
    } else if (t == u"authorizationStateWaitPassword") {
        next = "password";
        m_passwordHint = state.value("password_hint").toString();
    } else if (t == u"authorizationStateWaitRegistration") {
        next = "registration";
    } else if (t == u"authorizationStateWaitEmailAddress" || t == u"authorizationStateWaitEmailCode") {
        next = "email";
    } else if (t == u"authorizationStateWaitOtherDeviceConfirmation") {
        next = "other-device";
    } else if (t == u"authorizationStateReady") {
        next = "ready";
        m_td.send({{"@type", "getOption"}, {"name", "my_id"}}, [this](const QJsonObject &r) {
            m_myId = i64(r.value("value"));
            emit authStateChanged();
            emit meChanged();
        });
        // TDLib keeps notification groups only when asked to; one per chat
        // is what the shell shows.
        m_td.send({{"@type", "setOption"}, {"name", "notification_group_count_max"},
                   {"value", QJsonObject{{"@type", "optionValueInteger"}, {"value", "25"}}}});
        m_td.send({{"@type", "setOption"}, {"name", "notification_group_size_max"},
                   {"value", QJsonObject{{"@type", "optionValueInteger"}, {"value", "3"}}}});
        // Chats appear through updateNewChat and updateChatPosition.
        m_td.send({{"@type", "loadChats"}, {"chat_list", QJsonObject{{"@type", "chatListMain"}}}, {"limit", 40}});
        m_td.send({{"@type", "loadChats"}, {"chat_list", QJsonObject{{"@type", "chatListArchive"}}}, {"limit", 20}});
        if (m_reopen) {
            // Back from the background receiver: what came in meanwhile is in
            // TDLib's database, not in updates, so open views reload.
            m_reopen = false;
            if (m_openChat) m_td.send({{"@type", "openChat"}, {"chat_id", m_openChat}});
            emit reopened();
        }
    } else if (t == u"authorizationStateLoggingOut" || t == u"authorizationStateClosing") {
        next = "closing";
    } else if (t == u"authorizationStateClosed") {
        next = "closed";
        if (m_closed) {
            m_reopen = true;
            // Not announced: the window keeps its pages while TDLib is away.
            m_authState = QStringLiteral("closed");
            auto done = std::move(m_closed);
            m_closed = nullptr;
            done();
            return;
        }
        // Logged out: TDLib wants a fresh instance for the next sign-in.
        m_chats.clear();
        m_users.clear();
        m_files.clear();
        m_authState = "starting";
        emit authStateChanged();
        start();
        return;
    } else {
        next = "unsupported";
    }
    m_authState = next;
    setBusy(false);
    emit authStateChanged();
}

void Telegram::storeFile(const QJsonObject &file)
{
    const int id = file.value("id").toInt();
    if (!id) return;
    m_files.insert(id, file);
    if (file.value("local").toObject().value("is_downloading_completed").toBool()) m_fetching.remove(id);
}

// Files arrive inside chats, users and messages, not only in updateFile.
void Telegram::scanFiles(const QJsonValue &v)
{
    if (v.isObject()) {
        const QJsonObject o = v.toObject();
        if (type(o) == u"file") {
            if (!m_files.contains(o.value("id").toInt())) storeFile(o);
            return;
        }
        for (auto it = o.begin(); it != o.end(); ++it) {
            if (it.value().isObject() || it.value().isArray()) scanFiles(it.value());
        }
    } else if (v.isArray()) {
        for (const QJsonValue &e : v.toArray()) scanFiles(e);
    }
}

void Telegram::handleUpdate(const QJsonObject &u)
{
    const QString t = type(u);
    if (t == u"updateAuthorizationState") {
        handleAuth(u.value("authorization_state").toObject());
    } else if (t == u"updateConnectionState") {
        const QString s = type(u.value("state").toObject());
        m_connection = s == u"connectionStateWaitingForNetwork" ? "waiting-network"
                     : s == u"connectionStateUpdating"          ? "updating"
                     : s == u"connectionStateReady"             ? "ready"
                                                                : "connecting";
        emit connectionChanged();
    } else if (t == u"updateNewChat") {
        const QJsonObject c = u.value("chat").toObject();
        const qint64 id = i64(c.value("id"));
        scanFiles(c.value("photo"));
        m_chats.insert(id, c);
        for (const QJsonValue &p : c.value("positions").toArray()) {
            if (type(p.toObject().value("list").toObject()) == u"chatListArchive" && !m_hasArchive) {
                m_hasArchive = true;
                emit archiveChanged();
            }
        }
        emit chatChanged(id);
        emit chatPositionChanged(id);
    } else if (t == u"updateChatPosition" || t == u"updateChatLastMessage") {
        const qint64 id = i64(u.value("chat_id"));
        QJsonObject c = m_chats.value(id);
        QJsonArray positions = c.value("positions").toArray();
        QJsonArray incoming = t == u"updateChatPosition" ? QJsonArray{u.value("position")} : u.value("positions").toArray();
        if (t == u"updateChatLastMessage") {
            c.insert("last_message", u.value("last_message"));
            scanFiles(u.value("last_message"));
            positions = {};
        }
        for (const QJsonValue &pv : incoming) {
            const QJsonObject p = pv.toObject();
            const QJsonObject list = p.value("list").toObject();
            for (int i = 0; i < positions.size(); i++) {
                if (positions.at(i).toObject().value("list").toObject() == list) {
                    positions.removeAt(i);
                    break;
                }
            }
            if (i64(p.value("order")) != 0) positions.append(p);
            if (type(list) == u"chatListArchive" && i64(p.value("order")) != 0 && !m_hasArchive) {
                m_hasArchive = true;
                emit archiveChanged();
            }
        }
        c.insert("positions", positions);
        m_chats.insert(id, c);
        emit chatChanged(id);
        emit chatPositionChanged(id);
    } else if (t.startsWith("updateChat")) {
        const qint64 id = i64(u.value("chat_id"));
        if (!m_chats.contains(id)) return;
        QJsonObject c = m_chats.value(id);
        if (t == u"updateChatTitle") c.insert("title", u.value("title"));
        else if (t == u"updateChatPhoto") { c.insert("photo", u.value("photo")); scanFiles(u.value("photo")); }
        else if (t == u"updateChatReadInbox") { c.insert("unread_count", u.value("unread_count")); c.insert("last_read_inbox_message_id", u.value("last_read_inbox_message_id")); }
        else if (t == u"updateChatReadOutbox") { c.insert("last_read_outbox_message_id", u.value("last_read_outbox_message_id")); emit messageUpdate(u); }
        else if (t == u"updateChatUnreadMentionCount") c.insert("unread_mention_count", u.value("unread_mention_count"));
        else if (t == u"updateChatNotificationSettings") c.insert("notification_settings", u.value("notification_settings"));
        else if (t == u"updateChatPermissions") c.insert("permissions", u.value("permissions"));
        else if (t == u"updateChatDraftMessage") c.insert("draft_message", u.value("draft_message"));
        else if (t == u"updateChatIsMarkedAsUnread") c.insert("is_marked_as_unread", u.value("is_marked_as_unread"));
        else if (t == u"updateChatAvailableReactions") c.insert("available_reactions", u.value("available_reactions"));
        else if (t == u"updateChatAction") {
            const QJsonObject sender = u.value("sender_id").toObject();
            const qint64 who = i64(sender.value(sender.contains("user_id") ? "user_id" : "chat_id"));
            const QString action = type(u.value("action").toObject());
            if (action == u"chatActionCancel") m_typing[id].remove(who);
            else m_typing[id].insert(who, action);
            emit typingChanged(id);
            return;
        } else return;
        m_chats.insert(id, c);
        emit chatChanged(id);
    } else if (t == u"updateUser") {
        const QJsonObject user = u.value("user").toObject();
        const qint64 id = i64(user.value("id"));
        scanFiles(user.value("profile_photo"));
        m_users.insert(id, user);
        emit userChanged(id);
        if (id == m_myId) emit meChanged();
    } else if (t == u"updateUserStatus") {
        const qint64 id = i64(u.value("user_id"));
        QJsonObject user = m_users.value(id);
        user.insert("status", u.value("status"));
        m_users.insert(id, user);
        emit userChanged(id);
    } else if (t == u"updateSupergroup") {
        const QJsonObject g = u.value("supergroup").toObject();
        m_supergroups.insert(i64(g.value("id")), g);
    } else if (t == u"updateBasicGroup") {
        const QJsonObject g = u.value("basic_group").toObject();
        m_basicGroups.insert(i64(g.value("id")), g);
    } else if (t == u"updateSecretChat") {
        const QJsonObject s = u.value("secret_chat").toObject();
        m_secretChats.insert(s.value("id").toInt(), s);
        for (auto it = m_chats.cbegin(); it != m_chats.cend(); ++it) {
            const QJsonObject ct = it.value().value("type").toObject();
            if (ct.value("secret_chat_id").toInt() == s.value("id").toInt()) emit chatChanged(it.key());
        }
    } else if (t == u"updateFile") {
        const QJsonObject f = u.value("file").toObject();
        storeFile(f);
        emit fileChanged(f.value("id").toInt());
    } else if (t == u"updateChatFolders") {
        m_folders.clear();
        for (const QJsonValue &v : u.value("chat_folders").toArray()) {
            const QJsonObject f = v.toObject();
            m_folders.append(QVariantMap{{"id", f.value("id").toInt()},
                                         {"name", f.value("name").toObject().value("text").toObject().value("text").toString()}});
        }
        emit foldersChanged();
    } else if (t == u"updateUnreadChatCount") {
        const QString list = type(u.value("chat_list").toObject());
        const int n = u.value("unread_unmuted_count").toInt();
        if (list == u"chatListMain") m_unreadMain = n;
        else if (list == u"chatListArchive") m_unreadArchive = u.value("unread_count").toInt();
        emit unreadChanged();
    } else if (t == u"updateNewMessage" || t == u"updateMessageSendSucceeded" || t == u"updateMessageSendFailed"
               || t == u"updateMessageContent" || t == u"updateMessageEdited" || t == u"updateDeleteMessages"
               || t == u"updateMessageInteractionInfo" || t == u"updateMessageContentOpened"
               || t == u"updateMessageSendAcknowledged") {
        scanFiles(u);
        if (m_demo) {
            const QJsonObject m = u.value("message").toObject();
            if (t == u"updateNewMessage") {
                const qint64 chat = i64(m.value("chat_id"));
                m_demoHistory[chat].prepend(m);
                QJsonObject c = m_chats.value(chat);
                c.insert("last_message", m);
                m_chats.insert(chat, c);
                emit chatChanged(chat);
            }
        }
        emit messageUpdate(u);
    } else if (t == u"updateNotificationGroup" || t == u"updateActiveNotifications" || t == u"updateHavePendingNotifications") {
        scanFiles(u);
        emit notificationsChanged(u);
    }
}

QString Telegram::myName() const { return userName(m_myId); }
QString Telegram::myPhone() const
{
    const QString p = m_users.value(m_myId).value("phone_number").toString();
    return p.isEmpty() ? QString() : "+" + p;
}

QString Telegram::userName(qint64 userId) const
{
    const QJsonObject u = m_users.value(userId);
    const QString n = (u.value("first_name").toString() + " " + u.value("last_name").toString()).trimmed();
    if (!n.isEmpty()) return n;
    return u.isEmpty() ? QString() : tr("Deleted account");
}

QString Telegram::senderName(const QJsonObject &sender) const
{
    if (type(sender) == u"messageSenderUser") return userName(i64(sender.value("user_id")));
    return chatTitle(i64(sender.value("chat_id")));
}

QString Telegram::chatTitle(qint64 chatId) const
{
    if (chatKind(chatId) == u"saved") return tr("Saved messages");
    const QString t = m_chats.value(chatId).value("title").toString();
    return t.isEmpty() ? tr("Deleted account") : t;
}

QString Telegram::chatKind(qint64 chatId) const
{
    const QJsonObject ct = m_chats.value(chatId).value("type").toObject();
    const QString t = type(ct);
    if (t == u"chatTypePrivate") return i64(ct.value("user_id")) == m_myId && m_myId ? "saved" : "private";
    if (t == u"chatTypeSecret") return "secret";
    if (t == u"chatTypeSupergroup" && ct.value("is_channel").toBool()) return "channel";
    return "group";
}

qint64 Telegram::chatUserId(qint64 chatId) const
{
    const QJsonObject ct = m_chats.value(chatId).value("type").toObject();
    return ct.contains("user_id") ? i64(ct.value("user_id")) : 0;
}

QString Telegram::secretState(qint64 chatId) const
{
    const QJsonObject ct = m_chats.value(chatId).value("type").toObject();
    if (type(ct) != u"chatTypeSecret") return {};
    const QString s = type(m_secretChats.value(ct.value("secret_chat_id").toInt()).value("state").toObject());
    return s == u"secretChatStateReady" ? "ready" : s == u"secretChatStateClosed" ? "closed" : "pending";
}

QString Telegram::chatStatus(qint64 chatId) const
{
    const QString kind = chatKind(chatId);
    const QJsonObject ct = m_chats.value(chatId).value("type").toObject();
    if (kind == u"saved") return tr("Notes to yourself, on every device");
    if (kind == u"secret") {
        const QString s = secretState(chatId);
        return s == u"ready" ? tr("Encrypted end to end") : s == u"closed" ? tr("Secret chat ended") : tr("Waiting for them to come online");
    }
    if (kind == u"private") {
        const QJsonObject st = m_users.value(i64(ct.value("user_id"))).value("status").toObject();
        const QString s = type(st);
        if (s == u"userStatusOnline") return tr("Online");
        if (s == u"userStatusRecently") return tr("Last seen recently");
        if (s == u"userStatusLastWeek") return tr("Last seen this week");
        if (s == u"userStatusLastMonth") return tr("Last seen this month");
        if (s == u"userStatusOffline") {
            const QDateTime when = QDateTime::fromSecsSinceEpoch(st.value("was_online").toInteger());
            const qint64 mins = when.secsTo(QDateTime::currentDateTime()) / 60;
            if (mins < 1) return tr("Last seen just now");
            if (mins < 60) return tr("Last seen %n minutes ago", nullptr, int(mins));
            if (when.date() == QDate::currentDate()) return tr("Last seen today at %1").arg(when.toString("HH:mm"));
            return tr("Last seen %1").arg(QLocale().toString(when.date(), "d MMM"));
        }
        // Cloud chats are encrypted between phone and server, not end to end.
        return tr("Telegram cloud chat");
    }
    const QJsonObject g = type(ct) == u"chatTypeSupergroup" ? m_supergroups.value(i64(ct.value("supergroup_id")))
                                                           : m_basicGroups.value(i64(ct.value("basic_group_id")));
    const int n = g.value("member_count").toInt();
    if (kind == u"channel") return n > 0 ? tr("Channel, %Ln subscribers", nullptr, n) : tr("Channel");
    return n > 0 ? tr("Group, %Ln members", nullptr, n) : tr("Group");
}

QString Telegram::typingText(qint64 chatId) const
{
    const auto who = m_typing.value(chatId);
    if (who.isEmpty()) return {};
    const QString action = who.cbegin().value();
    QString doing = action == u"chatActionRecordingVoiceNote" ? tr("recording a voice message")
                  : action == u"chatActionUploadingPhoto"     ? tr("sending a photo")
                  : action == u"chatActionUploadingVideo"     ? tr("sending a video")
                                                              : tr("typing");
    if (chatKind(chatId) == u"private" || chatKind(chatId) == u"secret") return doing;
    return tr("%1 is %2").arg(userName(who.cbegin().key()).section(' ', 0, 0), doing);
}

bool Telegram::chatMuted(qint64 chatId) const
{
    return m_chats.value(chatId).value("notification_settings").toObject().value("mute_for").toInt() > 0;
}

bool Telegram::isMember(qint64 chatId) const
{
    const QJsonObject ct = m_chats.value(chatId).value("type").toObject();
    QJsonObject status;
    if (type(ct) == u"chatTypeSupergroup") status = m_supergroups.value(i64(ct.value("supergroup_id"))).value("status").toObject();
    else if (type(ct) == u"chatTypeBasicGroup") status = m_basicGroups.value(i64(ct.value("basic_group_id"))).value("status").toObject();
    else return true;
    const QString s = type(status);
    if (s == u"chatMemberStatusLeft" || s == u"chatMemberStatusBanned") return false;
    if (s == u"chatMemberStatusRestricted") return status.value("is_member").toBool();
    return !status.isEmpty();
}

bool Telegram::canPost(qint64 chatId) const
{
    if (m_demo) return true;
    const QJsonObject c = m_chats.value(chatId);
    const QJsonObject ct = c.value("type").toObject();
    const QString kind = chatKind(chatId);
    if (kind == u"secret") return secretState(chatId) == u"ready";
    if (kind == u"private" || kind == u"saved") return true;
    QJsonObject status;
    if (type(ct) == u"chatTypeSupergroup") status = m_supergroups.value(i64(ct.value("supergroup_id"))).value("status").toObject();
    else status = m_basicGroups.value(i64(ct.value("basic_group_id"))).value("status").toObject();
    const QString s = type(status);
    if (s == u"chatMemberStatusCreator") return true;
    if (s == u"chatMemberStatusAdministrator") {
        return kind != u"channel" || status.value("rights").toObject().value("can_post_messages").toBool();
    }
    if (kind == u"channel" || s == u"chatMemberStatusLeft" || s == u"chatMemberStatusBanned") return false;
    if (s == u"chatMemberStatusRestricted") return status.value("permissions").toObject().value("can_send_basic_messages").toBool();
    return c.value("permissions").toObject().value("can_send_basic_messages").toBool();
}

bool Telegram::canSendMedia(qint64 chatId) const
{
    if (!canPost(chatId)) return false;
    const QString kind = chatKind(chatId);
    if (kind != u"group") return true;
    return m_chats.value(chatId).value("permissions").toObject().value("can_send_photos").toBool();
}

QUrl Telegram::fileUrl(int fileId, bool fetch)
{
    const QJsonObject f = m_files.value(fileId);
    const QJsonObject local = f.value("local").toObject();
    if (local.value("is_downloading_completed").toBool() && !local.value("path").toString().isEmpty()) {
        return QUrl::fromLocalFile(local.value("path").toString());
    }
    if (fetch && fileId) download(fileId, 8);
    return {};
}

void Telegram::download(int fileId, int priority)
{
    if (m_demo || !fileId || m_fetching.contains(fileId)) return;
    m_fetching.insert(fileId);
    m_td.send({{"@type", "downloadFile"}, {"file_id", fileId}, {"priority", priority}, {"offset", 0}, {"limit", 0}, {"synchronous", false}},
              [this, fileId](const QJsonObject &r) {
                  if (type(r) == u"file") {
                      storeFile(r);
                      emit fileChanged(fileId);
                  } else {
                      m_fetching.remove(fileId);
                  }
              });
}

void Telegram::cancelDownload(int fileId)
{
    m_fetching.remove(fileId);
    m_td.send({{"@type", "cancelDownloadFile"}, {"file_id", fileId}, {"only_if_pending", false}});
}

QUrl Telegram::chatPhoto(qint64 chatId)
{
    const QJsonObject small = m_chats.value(chatId).value("photo").toObject().value("small").toObject();
    return small.isEmpty() ? QUrl() : fileUrl(small.value("id").toInt(), true);
}

void Telegram::startSecretChat(qint64 chatId)
{
    const qint64 user = chatUserId(chatId);
    if (!user) return;
    setBusy(true);
    m_td.send({{"@type", "createNewSecretChat"}, {"user_id", user}}, [this](const QJsonObject &r) {
        setBusy(false);
        if (type(r) == u"error") setError(friendly(r));
        else emit chatCreated(i64(r.value("id")));
    });
}

void Telegram::setMuted(qint64 chatId, bool muted)
{
    QJsonObject s = m_chats.value(chatId).value("notification_settings").toObject();
    s.insert("@type", "chatNotificationSettings");
    s.insert("use_default_mute_for", false);
    // TDLib's "forever": more than a year.
    s.insert("mute_for", muted ? 366 * 24 * 3600 : 0);
    m_td.send({{"@type", "setChatNotificationSettings"}, {"chat_id", chatId}, {"notification_settings", s}});
}

void Telegram::setPinned(qint64 chatId, bool pinned)
{
    m_td.send({{"@type", "toggleChatIsPinned"}, {"chat_list", QJsonObject{{"@type", "chatListMain"}}}, {"chat_id", chatId}, {"is_pinned", pinned}},
              [this](const QJsonObject &r) {
                  if (type(r) == u"error") setError(friendly(r));
              });
}

void Telegram::setArchived(qint64 chatId, bool archived)
{
    m_td.send({{"@type", "addChatToList"}, {"chat_id", chatId},
               {"chat_list", QJsonObject{{"@type", archived ? "chatListArchive" : "chatListMain"}}}});
}

void Telegram::markRead(qint64 chatId)
{
    const QJsonObject c = m_chats.value(chatId);
    const QJsonObject last = c.value("last_message").toObject();
    if (last.isEmpty()) return;
    m_td.send({{"@type", "viewMessages"}, {"chat_id", chatId}, {"message_ids", QJsonArray{last.value("id")}},
               {"source", QJsonObject{{"@type", "messageSourceChatList"}}}, {"force_read", true}});
}

void Telegram::joinChat(qint64 chatId) { request({{"@type", "joinChat"}, {"chat_id", chatId}}); }

QString Telegram::preview(const QJsonObject &message) const
{
    const QJsonObject content = message.value("content").toObject();
    const QString t = type(content);
    const QString caption = content.value("caption").toObject().value("text").toString();
    auto with = [&caption](const QString &what) { return caption.isEmpty() ? what : what + ", " + caption; };
    if (t == u"messageText") return content.value("text").toObject().value("text").toString();
    if (t == u"messagePhoto") return with(tr("Photo"));
    if (t == u"messageVideo") return with(tr("Video"));
    if (t == u"messageVoiceNote") return with(tr("Voice message"));
    if (t == u"messageVideoNote") return tr("Video message");
    if (t == u"messageAudio") return with(tr("Music"));
    if (t == u"messageDocument") return with(content.value("document").toObject().value("file_name").toString());
    if (t == u"messageSticker") return tr("%1 Sticker").arg(content.value("sticker").toObject().value("emoji").toString()).trimmed();
    if (t == u"messageAnimation") return with(tr("GIF"));
    if (t == u"messageLocation" || t == u"messageVenue") return tr("Location");
    if (t == u"messageContact") return tr("Contact");
    if (t == u"messagePoll") return tr("Poll");
    if (t == u"messageCall") return tr("Call");
    if (t == u"messageChatAddMembers" || t == u"messageChatJoinByLink" || t == u"messageChatJoinByRequest") return tr("Joined the group");
    if (t == u"messageChatDeleteMember") return tr("Left the group");
    if (t == u"messageChatChangeTitle") return tr("Changed the name");
    if (t == u"messageChatChangePhoto") return tr("Changed the photo");
    if (t == u"messagePinMessage") return tr("Pinned a message");
    if (t == u"messageSupergroupChatCreate" || t == u"messageBasicGroupChatCreate") return tr("Created the group");
    if (t == u"messageContactRegistered") return tr("Joined Telegram");
    if (t == u"messageScreenshotTaken") return tr("Took a screenshot");
    return tr("Message this app cannot show yet");
}

QVariantMap Telegram::chatInfo(qint64 chatId) const
{
    bool pinned = false, archived = false;
    for (const QJsonValue &v : m_chats.value(chatId).value("positions").toArray()) {
        const QJsonObject p = v.toObject();
        const QString list = type(p.value("list").toObject());
        if (list == u"chatListArchive") archived = true;
        if (list == u"chatListMain" && p.value("is_pinned").toBool()) pinned = true;
    }
    return {{"pinned", pinned}, {"archived", archived}};
}

qint64 Telegram::savedChatId()
{
    for (auto it = m_chats.cbegin(); it != m_chats.cend(); ++it) {
        if (chatKind(it.key()) == u"saved") return it.key();
    }
    if (m_myId && !m_demo) {
        m_td.send({{"@type", "createPrivateChat"}, {"user_id", m_myId}, {"force", false}}, [this](const QJsonObject &r) {
            if (type(r) == u"chat") emit chatCreated(i64(r.value("id")));
        });
    }
    return 0;
}
