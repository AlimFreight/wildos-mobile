#include "messages.h"

#include "telegram.h"

#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QLocale>
#include <QMimeDatabase>
#include <QUrl>

Telegram *MessageModel::s_tg = nullptr;

namespace {
QString type(const QJsonObject &o) { return o.value("@type").toString(); }
qint64 i64(const QJsonValue &v) { return v.isString() ? v.toString().toLongLong() : v.toInteger(); }

QString stampText(const QDateTime &t)
{
    const QDate today = QDate::currentDate();
    const QString time = t.toString("HH:mm");
    if (t.date() == today) return QObject::tr("Today %1").arg(time);
    if (t.date() == today.addDays(-1)) return QObject::tr("Yesterday %1").arg(time);
    if (t.date().daysTo(today) < 7) return QLocale().dayName(t.date().dayOfWeek()) + " " + time;
    if (t.date().year() == today.year()) return QLocale().toString(t.date(), "d MMMM") + " " + time;
    return QLocale().toString(t.date(), "d MMMM yyyy");
}

// Telegram packs a voice message's loudness as 5-bit values.
QVariantList decodeWaveform(const QString &base64)
{
    const QByteArray bytes = QByteArray::fromBase64(base64.toLatin1());
    QVariantList out;
    const int count = bytes.size() * 8 / 5;
    for (int i = 0; i < count; i++) {
        const int bit = i * 5;
        const int byte = bit / 8, shift = bit % 8;
        int v = (uchar(bytes.at(byte)) >> shift);
        if (shift > 3 && byte + 1 < bytes.size()) v |= uchar(bytes.at(byte + 1)) << (8 - shift);
        out.append((v & 31) / 31.0);
    }
    return out;
}

QString escape(const QString &s) { return s.toHtmlEscaped().replace('\n', "<br>"); }
}

MessageModel::MessageModel(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(s_tg, &Telegram::messageUpdate, this, &MessageModel::onUpdate);
    connect(s_tg, &Telegram::reopened, this, [this] {
        const qint64 id = m_chatId;
        m_chatId = 0;
        setChatId(id);
    });
    connect(s_tg, &Telegram::fileChanged, this, [this](int fileId) {
        for (int i = 0; i < m_messages.size(); i++) {
            const QJsonObject c = m_messages.at(i).value("content").toObject();
            const int a = attachmentFile(c).value("id").toInt();
            const int b = mediaFile(c).value("id").toInt();
            if (a == fileId || b == fileId) changed(i);
        }
    });
    connect(s_tg, &Telegram::userChanged, this, [this] {
        if (!m_messages.isEmpty()) emit dataChanged(index(0), index(m_messages.size() - 1), {SenderRole});
    });
}

void MessageModel::setChatId(qint64 id)
{
    if (id == m_chatId) return;
    m_chatId = id;
    m_serial++;
    beginResetModel();
    m_messages.clear();
    endResetModel();
    m_atStart = false;
    m_sponsored = {};
    emit sponsoredChanged();
    emit chatIdChanged();
    emit countChanged();
    if (!id) return;
    if (s_tg->demo()) {
        m_atStart = true;
        append(s_tg->demoHistory(id));
        emit loadingChanged();
        return;
    }
    loadOlder();
    if (s_tg->chatKind(id) == u"channel") fetchSponsored();
}

void MessageModel::loadOlder()
{
    if (m_loading || m_atStart || !m_chatId || s_tg->demo()) return;
    m_loading = true;
    emit loadingChanged();
    const int serial = m_serial;
    const qint64 from = m_messages.isEmpty() ? 0 : i64(m_messages.last().value("id"));
    s_tg->td()->send({{"@type", "getChatHistory"}, {"chat_id", m_chatId}, {"from_message_id", from}, {"offset", 0},
                      {"limit", 40}, {"only_local", false}},
                     [this, serial](const QJsonObject &r) {
                         if (serial != m_serial) return;
                         m_loading = false;
                         const QJsonArray list = r.value("messages").toArray();
                         if (type(r) == u"error" || list.isEmpty()) m_atStart = true;
                         else append(list);
                         emit loadingChanged();
                         // TDLib may answer the first page with only what it has
                         // locally; ask again until the screen is full.
                         if (!m_atStart && m_messages.size() < 20) loadOlder();
                     });
}

void MessageModel::append(const QJsonArray &older)
{
    QList<QJsonObject> add;
    for (const QJsonValue &v : older) {
        const QJsonObject m = v.toObject();
        if (find(i64(m.value("id"))) < 0) add.append(m);
    }
    if (add.isEmpty()) {
        m_atStart = true;
        return;
    }
    const int first = m_messages.size();
    // The previous oldest row may lose its date stamp now that older ones exist.
    beginInsertRows({}, first, first + add.size() - 1);
    m_messages.append(add);
    endInsertRows();
    if (first > 0) changed(first - 1);
    emit countChanged();
}

int MessageModel::find(qint64 id) const
{
    for (int i = 0; i < m_messages.size(); i++) {
        if (i64(m_messages.at(i).value("id")) == id) return i;
    }
    return -1;
}

int MessageModel::rowOf(qint64 messageId) const { return find(messageId); }

void MessageModel::changed(int row)
{
    if (row >= 0 && row < m_messages.size()) emit dataChanged(index(row), index(row));
}

void MessageModel::insertNew(const QJsonObject &m)
{
    if (find(i64(m.value("id"))) >= 0) return;
    beginInsertRows({}, 0, 0);
    m_messages.prepend(m);
    endInsertRows();
    if (m_messages.size() > 1) changed(1);
    emit countChanged();
}

void MessageModel::replace(qint64 oldId, const QJsonObject &m)
{
    const int row = find(oldId);
    if (row < 0) return;
    m_messages[row] = m;
    changed(row);
}

void MessageModel::onUpdate(const QJsonObject &u)
{
    const QString t = type(u);
    const qint64 chat = i64(u.contains("chat_id") ? u.value("chat_id") : u.value("message").toObject().value("chat_id"));
    if (chat != m_chatId || !m_chatId) return;
    if (t == u"updateNewMessage") {
        insertNew(u.value("message").toObject());
    } else if (t == u"updateMessageSendSucceeded" || t == u"updateMessageSendFailed") {
        replace(i64(u.value("old_message_id")), u.value("message").toObject());
        if (t == u"updateMessageSendFailed") emit failed(u.value("error").toObject().value("message").toString());
    } else if (t == u"updateMessageContent") {
        const int row = find(i64(u.value("message_id")));
        if (row >= 0) {
            m_messages[row].insert("content", u.value("new_content"));
            changed(row);
        }
    } else if (t == u"updateMessageEdited") {
        const int row = find(i64(u.value("message_id")));
        if (row >= 0) {
            m_messages[row].insert("edit_date", u.value("edit_date"));
            changed(row);
        }
    } else if (t == u"updateMessageInteractionInfo") {
        const int row = find(i64(u.value("message_id")));
        if (row >= 0) {
            m_messages[row].insert("interaction_info", u.value("interaction_info"));
            changed(row);
        }
    } else if (t == u"updateMessageContentOpened") {
        const int row = find(i64(u.value("message_id")));
        if (row >= 0) {
            QJsonObject c = m_messages[row].value("content").toObject();
            c.insert("is_listened", true);
            m_messages[row].insert("content", c);
            changed(row);
        }
    } else if (t == u"updateDeleteMessages") {
        if (u.value("from_cache").toBool()) return;
        for (const QJsonValue &v : u.value("message_ids").toArray()) {
            const int row = find(i64(v));
            if (row < 0) continue;
            beginRemoveRows({}, row, row);
            m_messages.removeAt(row);
            endRemoveRows();
            changed(row);
        }
        emit countChanged();
    } else if (t == u"updateChatReadOutbox") {
        if (!m_messages.isEmpty()) emit dataChanged(index(0), index(m_messages.size() - 1), {StateRole});
    }
}

void MessageModel::fetchSponsored()
{
    const int serial = m_serial;
    s_tg->td()->send({{"@type", "getChatSponsoredMessages"}, {"chat_id", m_chatId}}, [this, serial](const QJsonObject &r) {
        if (serial != m_serial) return;
        const QJsonArray list = r.value("messages").toArray();
        m_sponsored = list.isEmpty() ? QJsonObject{} : list.first().toObject();
        emit sponsoredChanged();
    });
}

QVariantMap MessageModel::sponsored() const
{
    if (m_sponsored.isEmpty()) return {};
    const QJsonObject content = m_sponsored.value("content").toObject();
    return {{"messageId", i64(m_sponsored.value("message_id"))},
            {"title", m_sponsored.value("title").toString()},
            {"text", s_tg->preview(QJsonObject{{"content", content}})},
            {"button", m_sponsored.value("button_text").toString()},
            {"url", m_sponsored.value("sponsor").toObject().value("url").toString()},
            {"info", m_sponsored.value("additional_info").toString()},
            {"recommended", m_sponsored.value("is_recommended").toBool()}};
}

void MessageModel::openSponsor(qint64 messageId)
{
    s_tg->td()->send({{"@type", "clickChatSponsoredMessage"}, {"chat_id", m_chatId}, {"message_id", messageId},
                      {"is_media_click", false}, {"from_fullscreen", false}});
}

QJsonObject MessageModel::fakeMessage(const QJsonObject &content, qint64 replyTo)
{
    QJsonObject m{{"@type", "message"}, {"id", m_nextFakeId++}, {"chat_id", m_chatId}, {"is_outgoing", true},
                  {"date", QDateTime::currentSecsSinceEpoch()}, {"content", content},
                  {"sender_id", QJsonObject{{"@type", "messageSenderUser"}, {"user_id", s_tg->myId()}}}};
    if (replyTo) m.insert("reply_to", QJsonObject{{"@type", "messageReplyToMessage"}, {"chat_id", m_chatId}, {"message_id", replyTo}});
    return m;
}

void MessageModel::send(const QJsonObject &content, qint64 replyTo)
{
    if (s_tg->demo()) {
        QJsonObject shown = content;
        if (type(content) == u"inputMessageText") shown = {{"@type", "messageText"}, {"text", content.value("text")}};
        s_tg->inject({{"@type", "updateNewMessage"}, {"message", fakeMessage(shown, replyTo)}});
        emit sent();
        return;
    }
    QJsonObject req{{"@type", "sendMessage"}, {"chat_id", m_chatId}, {"input_message_content", content}};
    if (replyTo) req.insert("reply_to", QJsonObject{{"@type", "inputMessageReplyToMessage"}, {"message_id", replyTo}});
    s_tg->td()->send(req, [this](const QJsonObject &r) {
        if (type(r) == u"error") emit failed(r.value("message").toString());
        else emit sent();
    });
}

void MessageModel::sendText(const QString &text, qint64 replyTo)
{
    const QString body = text.trimmed();
    if (body.isEmpty()) return;
    // Markdown-style entities and links are found by TDLib, as other
    // clients do, so a pasted link becomes a link for everyone.
    QJsonObject formatted{{"@type", "formattedText"}, {"text", body}, {"entities", QJsonArray{}}};
    if (!s_tg->demo()) {
        const QJsonObject parsed = Td::execute({{"@type", "getTextEntities"}, {"text", body}});
        formatted.insert("entities", parsed.value("entities"));
    }
    send({{"@type", "inputMessageText"}, {"text", formatted}, {"clear_draft", true}}, replyTo);
}

void MessageModel::edit(qint64 messageId, const QString &text)
{
    const QString body = text.trimmed();
    if (body.isEmpty()) return;
    if (s_tg->demo()) {
        const int row = find(messageId);
        if (row < 0) return;
        QJsonObject c{{"@type", "messageText"}, {"text", QJsonObject{{"@type", "formattedText"}, {"text", body}}}};
        s_tg->inject({{"@type", "updateMessageContent"}, {"chat_id", m_chatId}, {"message_id", messageId}, {"new_content", c}});
        s_tg->inject({{"@type", "updateMessageEdited"}, {"chat_id", m_chatId}, {"message_id", messageId},
                      {"edit_date", QDateTime::currentSecsSinceEpoch()}});
        return;
    }
    const QJsonObject parsed = Td::execute({{"@type", "getTextEntities"}, {"text", body}});
    QJsonObject formatted{{"@type", "formattedText"}, {"text", body}, {"entities", parsed.value("entities")}};
    s_tg->td()->send({{"@type", "editMessageText"}, {"chat_id", m_chatId}, {"message_id", messageId},
                      {"input_message_content", QJsonObject{{"@type", "inputMessageText"}, {"text", formatted}}}},
                     [this](const QJsonObject &r) {
                         if (type(r) == u"error") emit failed(r.value("message").toString());
                     });
}

void MessageModel::remove(qint64 messageId, bool forEveryone)
{
    if (s_tg->demo()) {
        s_tg->inject({{"@type", "updateDeleteMessages"}, {"chat_id", m_chatId}, {"message_ids", QJsonArray{messageId}},
                      {"is_permanent", true}, {"from_cache", false}});
        return;
    }
    s_tg->td()->send({{"@type", "deleteMessages"}, {"chat_id", m_chatId}, {"message_ids", QJsonArray{messageId}}, {"revoke", forEveryone}},
                     [this](const QJsonObject &r) {
                         if (type(r) == u"error") emit failed(r.value("message").toString());
                     });
}

void MessageModel::react(qint64 messageId, const QString &emoji)
{
    const int row = find(messageId);
    if (row < 0) return;
    bool chosen = false;
    const QJsonArray reactions = m_messages.at(row).value("interaction_info").toObject().value("reactions").toObject().value("reactions").toArray();
    for (const QJsonValue &v : reactions) {
        const QJsonObject r = v.toObject();
        if (r.value("type").toObject().value("emoji").toString() == emoji && r.value("is_chosen").toBool()) chosen = true;
    }
    const QJsonObject reactionType{{"@type", "reactionTypeEmoji"}, {"emoji", emoji}};
    if (s_tg->demo()) {
        QJsonArray next;
        bool found = false;
        for (const QJsonValue &v : reactions) {
            QJsonObject r = v.toObject();
            if (r.value("type").toObject().value("emoji").toString() == emoji) {
                found = true;
                r.insert("is_chosen", !chosen);
                r.insert("total_count", r.value("total_count").toInt() + (chosen ? -1 : 1));
                if (r.value("total_count").toInt() <= 0) continue;
            }
            next.append(r);
        }
        if (!found) next.append(QJsonObject{{"type", reactionType}, {"total_count", 1}, {"is_chosen", true}});
        QJsonObject info = m_messages.at(row).value("interaction_info").toObject();
        info.insert("reactions", QJsonObject{{"reactions", next}});
        s_tg->inject({{"@type", "updateMessageInteractionInfo"}, {"chat_id", m_chatId}, {"message_id", messageId}, {"interaction_info", info}});
        return;
    }
    if (chosen) {
        s_tg->td()->send({{"@type", "removeMessageReaction"}, {"chat_id", m_chatId}, {"message_id", messageId}, {"reaction_type", reactionType}});
    } else {
        s_tg->td()->send({{"@type", "addMessageReaction"}, {"chat_id", m_chatId}, {"message_id", messageId}, {"reaction_type", reactionType},
                          {"is_big", false}, {"update_recent_reactions", true}},
                         [this](const QJsonObject &r) {
                             if (type(r) == u"error") emit failed(r.value("message").toString());
                         });
    }
}

void MessageModel::sendMedia(const QString &path, const QString &caption, qint64 replyTo)
{
    const QString mime = QMimeDatabase().mimeTypeForFile(path).name();
    const QJsonObject file{{"@type", "inputFileLocal"}, {"path", path}};
    const QJsonObject cap{{"@type", "formattedText"}, {"text", caption.trimmed()}};
    QJsonObject content;
    if (mime.startsWith("image/") && mime != u"image/gif" && mime != u"image/svg+xml") {
        const QSize size = QImageReader(path).size();
        content = {{"@type", "inputMessagePhoto"}, {"caption", cap},
                   {"photo", QJsonObject{{"@type", "inputPhoto"}, {"photo", file}, {"width", size.width()}, {"height", size.height()}}}};
        if (s_tg->demo()) content = {{"@type", "messagePhoto"}, {"caption", cap}, {"local_path", path}};
    } else if (mime.startsWith("video/")) {
        content = {{"@type", "inputMessageVideo"}, {"caption", cap},
                   {"video", QJsonObject{{"@type", "inputVideo"}, {"video", file}, {"supports_streaming", true}}}};
        if (s_tg->demo()) content = {{"@type", "messageVideo"}, {"caption", cap}, {"local_path", path}};
    } else {
        content = {{"@type", "inputMessageDocument"}, {"caption", cap},
                   {"document", QJsonObject{{"@type", "inputDocument"}, {"document", file}}}};
        if (s_tg->demo()) content = {{"@type", "messageDocument"}, {"caption", cap}, {"local_path", path},
                                     {"document", QJsonObject{{"file_name", QFileInfo(path).fileName()}}}};
    }
    send(content, replyTo);
}

void MessageModel::sendVoice(const QString &path, int seconds, const QString &waveform, qint64 replyTo)
{
    if (s_tg->demo()) {
        send({{"@type", "messageVoiceNote"}, {"local_path", path},
              {"voice_note", QJsonObject{{"duration", seconds}, {"waveform", waveform}}}}, replyTo);
        return;
    }
    send({{"@type", "inputMessageVoiceNote"},
          {"voice_note", QJsonObject{{"@type", "inputVoiceNote"}, {"voice_note", QJsonObject{{"@type", "inputFileLocal"}, {"path", path}}},
                                     {"duration", seconds}, {"waveform", waveform}}}},
         replyTo);
}

void MessageModel::retry(qint64 messageId)
{
    s_tg->td()->send({{"@type", "resendMessages"}, {"chat_id", m_chatId}, {"message_ids", QJsonArray{messageId}}, {"quote", QJsonValue()}});
}

void MessageModel::viewed(const QVariantList &ids)
{
    if (ids.isEmpty()) return;
    if (s_tg->demo()) {
        s_tg->inject({{"@type", "updateChatReadInbox"}, {"chat_id", m_chatId}, {"unread_count", 0},
                      {"last_read_inbox_message_id", ids.first().toLongLong()}});
        return;
    }
    QJsonArray list;
    for (const QVariant &v : ids) list.append(v.toLongLong());
    s_tg->td()->send({{"@type", "viewMessages"}, {"chat_id", m_chatId}, {"message_ids", list},
                      {"source", QJsonObject{{"@type", "messageSourceChatHistory"}}}, {"force_read", true}});
}

void MessageModel::listened(qint64 messageId)
{
    if (s_tg->demo()) return;
    s_tg->td()->send({{"@type", "openMessageContent"}, {"chat_id", m_chatId}, {"message_id", messageId}});
}

void MessageModel::typing(bool recordingVoice)
{
    if (s_tg->demo() || !m_chatId) return;
    s_tg->td()->send({{"@type", "sendChatAction"}, {"chat_id", m_chatId},
                      {"action", QJsonObject{{"@type", recordingVoice ? "chatActionRecordingVoiceNote" : "chatActionTyping"}}}});
}

void MessageModel::askProperties(qint64 messageId)
{
    const int row = find(messageId);
    if (row < 0) return;
    const QJsonObject m = m_messages.at(row);
    if (s_tg->demo()) {
        const bool mine = m.value("is_outgoing").toBool();
        emit propertiesReady(messageId, {{"canEdit", mine && type(m.value("content").toObject()) == u"messageText"},
                                         {"canDeleteForAll", mine}, {"canDeleteForMe", true}, {"canReply", true},
                                         {"canCopy", true}, {"reactions", QVariantList{"❤️", "\U0001F44D", "\U0001F602", "\U0001F62E", "\U0001F622", "\U0001F64F"}}});
        return;
    }
    s_tg->td()->send({{"@type", "getMessageProperties"}, {"chat_id", m_chatId}, {"message_id", messageId}},
                     [this, messageId](const QJsonObject &p) {
                         QVariantMap props{{"canEdit", p.value("can_be_edited").toBool()},
                                           {"canDeleteForAll", p.value("can_be_deleted_for_all_users").toBool()},
                                           {"canDeleteForMe", p.value("can_be_deleted_only_for_self").toBool()},
                                           {"canReply", p.value("can_be_replied").toBool()},
                                           {"canCopy", p.value("can_be_copied").toBool() || !p.contains("can_be_copied")}};
                         s_tg->td()->send({{"@type", "getMessageAvailableReactions"}, {"chat_id", m_chatId}, {"message_id", messageId}, {"row_size", 6}},
                                          [this, messageId, props](const QJsonObject &r) mutable {
                                              QVariantList emoji;
                                              for (const char *key : {"top_reactions", "recent_reactions", "popular_reactions"}) {
                                                  for (const QJsonValue &v : r.value(key).toArray()) {
                                                      const QJsonObject rt = v.toObject().value("type").toObject();
                                                      const QString e = rt.value("emoji").toString();
                                                      if (!e.isEmpty() && !v.toObject().value("needs_premium").toBool() && !emoji.contains(e)) emoji.append(e);
                                                      if (emoji.size() >= 6) break;
                                                  }
                                              }
                                              props.insert("reactions", emoji);
                                              emit propertiesReady(messageId, props);
                                          });
                     });
}

QString MessageModel::plainText(qint64 messageId) const
{
    const int row = find(messageId);
    if (row < 0) return {};
    const QJsonObject c = m_messages.at(row).value("content").toObject();
    if (type(c) == u"messageText") return c.value("text").toObject().value("text").toString();
    return c.value("caption").toObject().value("text").toString();
}

// Text with its links made into links, everything else escaped. Offsets
// are in UTF-16 code units, as QString's are.
QString MessageModel::richText(const QJsonObject &formatted) const
{
    const QString text = formatted.value("text").toString();
    QString out;
    int pos = 0;
    for (const QJsonValue &v : formatted.value("entities").toArray()) {
        const QJsonObject e = v.toObject();
        const int off = e.value("offset").toInt(), len = e.value("length").toInt();
        if (off < pos || off + len > text.size()) continue;
        const QString et = type(e.value("type").toObject());
        const QString part = text.mid(off, len);
        QString href;
        if (et == u"textEntityTypeUrl") href = part.contains("://") ? part : "https://" + part;
        else if (et == u"textEntityTypeTextUrl") href = e.value("type").toObject().value("url").toString();
        else if (et == u"textEntityTypeEmailAddress") href = "mailto:" + part;
        else if (et == u"textEntityTypePhoneNumber") href = "tel:" + part;
        else if (et == u"textEntityTypeMention") href = "https://t.me/" + part.mid(1);
        QString styled;
        if (!href.isEmpty()) styled = QString("<a href=\"%1\">%2</a>").arg(href.toHtmlEscaped(), escape(part));
        else if (et == u"textEntityTypeBold") styled = "<b>" + escape(part) + "</b>";
        else if (et == u"textEntityTypeItalic") styled = "<i>" + escape(part) + "</i>";
        else if (et == u"textEntityTypeCode" || et == u"textEntityTypePre") styled = "<code>" + escape(part) + "</code>";
        else if (et == u"textEntityTypeStrikethrough") styled = "<s>" + escape(part) + "</s>";
        else continue;
        out += escape(text.mid(pos, off - pos)) + styled;
        pos = off + len;
    }
    out += escape(text.mid(pos));
    return out;
}

QJsonObject MessageModel::mediaFile(const QJsonObject &content, int *width, int *height) const
{
    const QString t = type(content);
    QJsonObject best;
    if (t == u"messagePhoto") {
        // The largest size up to 1280 points wide: sharp on the phone, and
        // not the full original over mobile data.
        for (const QJsonValue &v : content.value("photo").toObject().value("sizes").toArray()) {
            const QJsonObject s = v.toObject();
            if (best.isEmpty() || (s.value("width").toInt() <= 1280 && s.value("width").toInt() > best.value("width").toInt())) best = s;
        }
        if (width) *width = best.value("width").toInt();
        if (height) *height = best.value("height").toInt();
        return best.value("photo").toObject();
    }
    QJsonObject thumb;
    if (t == u"messageVideo") thumb = content.value("video").toObject();
    else if (t == u"messageAnimation") thumb = content.value("animation").toObject();
    else if (t == u"messageSticker") thumb = content.value("sticker").toObject();
    else if (t == u"messageDocument") thumb = content.value("document").toObject();
    if (thumb.isEmpty()) return {};
    if (width) *width = thumb.value("width").toInt();
    if (height) *height = thumb.value("height").toInt();
    if (t == u"messageSticker" && type(thumb.value("format").toObject()) == u"stickerFormatWebp") return thumb.value("sticker").toObject();
    return thumb.value("thumbnail").toObject().value("file").toObject();
}

QJsonObject MessageModel::attachmentFile(const QJsonObject &content) const
{
    const QString t = type(content);
    if (t == u"messageVideo") return content.value("video").toObject().value("video").toObject();
    if (t == u"messageVoiceNote") return content.value("voice_note").toObject().value("voice").toObject();
    if (t == u"messageDocument") return content.value("document").toObject().value("document").toObject();
    if (t == u"messageAudio") return content.value("audio").toObject().value("audio").toObject();
    if (t == u"messageAnimation") return content.value("animation").toObject().value("animation").toObject();
    if (t == u"messageVideoNote") return content.value("video_note").toObject().value("video").toObject();
    return {};
}

int MessageModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : m_messages.size(); }

QVariant MessageModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_messages.size()) return {};
    const int row = index.row();
    const QJsonObject m = m_messages.at(row);
    const QJsonObject c = m.value("content").toObject();
    const QString ct = type(c);
    switch (role) {
    case MessageIdRole: return i64(m.value("id"));
    case OutgoingRole: return m.value("is_outgoing").toBool() && s_tg->chatKind(m_chatId) != u"channel";
    case KindRole: {
        if (ct == u"messageText") return "text";
        if (ct == u"messagePhoto") return "photo";
        if (ct == u"messageVideo" || ct == u"messageAnimation" || ct == u"messageVideoNote") return "video";
        if (ct == u"messageVoiceNote") return "voice";
        if (ct == u"messageDocument" || ct == u"messageAudio") return "file";
        if (ct == u"messageSticker") return "sticker";
        const QString p = s_tg->preview(m);
        if (ct.startsWith("messageChat") || ct.startsWith("messageSupergroup") || ct.startsWith("messageBasicGroup")
            || ct == u"messagePinMessage" || ct == u"messageContactRegistered" || ct == u"messageScreenshotTaken")
            return "service";
        return "other";
    }
    case TextRole: {
        if (ct == u"messageText") return richText(c.value("text").toObject());
        if (ct == u"messageLocation" || ct == u"messageVenue") {
            const QJsonObject l = c.value(ct == u"messageVenue" ? "venue" : "location").toObject();
            const QJsonObject loc = ct == u"messageVenue" ? l.value("location").toObject() : l;
            const QString lat = QString::number(loc.value("latitude").toDouble(), 'f', 5);
            const QString lon = QString::number(loc.value("longitude").toDouble(), 'f', 5);
            // OpenStreetMap: a map anyone can open, no account, no app needed.
            return QStringLiteral("<a href=\"https://www.openstreetmap.org/?mlat=%1&mlon=%2#map=16/%1/%2\">%3</a><br>%1, %2")
                .arg(lat, lon, tr("Location"));
        }
        if (c.contains("caption")) return richText(c.value("caption").toObject());
        const QString kind = data(index, KindRole).toString();
        if (kind == u"service") return escape(s_tg->senderName(m.value("sender_id").toObject()) + " " + s_tg->preview(m).toLower());
        if (kind == u"other") return escape(s_tg->preview(m));
        return QString();
    }
    case StampRole: {
        const QDateTime t = QDateTime::fromSecsSinceEpoch(m.value("date").toInteger());
        if (row == m_messages.size() - 1) return m_atStart || s_tg->demo() ? stampText(t) : QString();
        const QDateTime prev = QDateTime::fromSecsSinceEpoch(m_messages.at(row + 1).value("date").toInteger());
        return prev.date() != t.date() || prev.secsTo(t) > 3600 ? stampText(t) : QString();
    }
    case TimeRole: return QDateTime::fromSecsSinceEpoch(m.value("date").toInteger()).toString("HH:mm");
    case SenderRole: {
        const QString kind = s_tg->chatKind(m_chatId);
        if (kind != u"group" || m.value("is_outgoing").toBool()) return QString();
        const QJsonObject sender = m.value("sender_id").toObject();
        if (row + 1 < m_messages.size() && m_messages.at(row + 1).value("sender_id").toObject() == sender
            && data(index, StampRole).toString().isEmpty())
            return QString();
        return s_tg->senderName(sender);
    }
    case SenderToneRole: {
        const QJsonObject s = m.value("sender_id").toObject();
        return int(i64(s.value(s.contains("user_id") ? "user_id" : "chat_id")) % 6);
    }
    case EditedRole: return m.value("edit_date").toInteger() > 0;
    case StateRole: {
        const QString st = type(m.value("sending_state").toObject());
        if (st == u"messageSendingStatePending") return "sending";
        if (st == u"messageSendingStateFailed") return "failed";
        if (!m.value("is_outgoing").toBool()) return "received";
        return i64(m.value("id")) <= i64(s_tg->chatJson(m_chatId).value("last_read_outbox_message_id")) ? "read" : "sent";
    }
    case ReplyIdRole: return i64(m.value("reply_to").toObject().value("message_id"));
    case ReplyNameRole:
    case ReplyTextRole: {
        const QJsonObject r = m.value("reply_to").toObject();
        if (type(r) != u"messageReplyToMessage") return QString();
        const int at = find(i64(r.value("message_id")));
        QJsonObject target = at >= 0 ? m_messages.at(at) : QJsonObject{};
        if (target.isEmpty() && r.contains("content")) target = QJsonObject{{"content", r.value("content")}};
        if (role == ReplyTextRole) {
            const QString q = r.value("quote").toObject().value("text").toObject().value("text").toString();
            return q.isEmpty() ? (target.isEmpty() ? tr("Earlier message") : s_tg->preview(target).simplified()) : q;
        }
        if (target.value("is_outgoing").toBool()) return tr("You");
        return target.contains("sender_id") ? s_tg->senderName(target.value("sender_id").toObject()) : tr("Reply");
    }
    case ReactionsRole: {
        QVariantList out;
        for (const QJsonValue &v : m.value("interaction_info").toObject().value("reactions").toObject().value("reactions").toArray()) {
            const QJsonObject r = v.toObject();
            const QString e = r.value("type").toObject().value("emoji").toString();
            if (e.isEmpty()) continue;
            out.append(QVariantMap{{"emoji", e}, {"count", r.value("total_count").toInt()}, {"chosen", r.value("is_chosen").toBool()}});
        }
        return out;
    }
    case MediaUrlRole: {
        if (c.contains("local_path") && (ct == u"messagePhoto")) return QUrl::fromLocalFile(c.value("local_path").toString());
        const QJsonObject f = mediaFile(c);
        return f.isEmpty() ? QUrl() : const_cast<Telegram *>(s_tg)->fileUrl(f.value("id").toInt(), true);
    }
    case ThumbUrlRole: {
        QJsonObject holder = ct == u"messagePhoto" ? c.value("photo").toObject()
                           : ct == u"messageVideo" ? c.value("video").toObject()
                           : ct == u"messageAnimation" ? c.value("animation").toObject()
                                                       : c.value("document").toObject();
        const QString data = holder.value("minithumbnail").toObject().value("data").toString();
        return data.isEmpty() ? QString() : "data:image/jpeg;base64," + data;
    }
    case MediaWidthRole:
    case MediaHeightRole: {
        int w = 0, h = 0;
        mediaFile(c, &w, &h);
        if (!w && c.contains("local_path")) {
            const QSize s = QImageReader(c.value("local_path").toString()).size();
            w = s.width();
            h = s.height();
        }
        return role == MediaWidthRole ? w : h;
    }
    case DurationRole: {
        const QJsonObject holder = ct == u"messageVoiceNote" ? c.value("voice_note").toObject()
                                 : ct == u"messageVideo"     ? c.value("video").toObject()
                                 : ct == u"messageAudio"     ? c.value("audio").toObject()
                                                             : c.value("video_note").toObject();
        return holder.value("duration").toInt();
    }
    case FileIdRole: return attachmentFile(c).value("id").toInt();
    case FileNameRole: {
        if (ct == u"messageDocument") return c.value("document").toObject().value("file_name").toString();
        if (ct == u"messageAudio") return c.value("audio").toObject().value("title").toString();
        return QString();
    }
    case FileSizeRole: {
        const qint64 n = i64(attachmentFile(c).value("size"));
        return n > 0 ? QLocale().formattedDataSize(n, 1, QLocale::DataSizeTraditionalFormat) : QString();
    }
    case FileUrlRole: {
        if (c.contains("local_path")) return QUrl::fromLocalFile(c.value("local_path").toString());
        const QJsonObject f = s_tg->fileJson(attachmentFile(c).value("id").toInt());
        const QJsonObject local = f.value("local").toObject();
        return local.value("is_downloading_completed").toBool() ? QUrl::fromLocalFile(local.value("path").toString()) : QUrl();
    }
    case ProgressRole: {
        const QJsonObject f = s_tg->fileJson(attachmentFile(c).value("id").toInt());
        const qint64 size = qMax(i64(f.value("size")), i64(f.value("expected_size")));
        const QJsonObject local = f.value("local").toObject();
        if (!local.value("is_downloading_active").toBool()) return -1.0;
        return size > 0 ? double(i64(local.value("downloaded_size"))) / size : 0.0;
    }
    case WaveformRole: return decodeWaveform(c.value("voice_note").toObject().value("waveform").toString());
    case ListenedRole: return c.value("is_listened").toBool() || m.value("is_outgoing").toBool();
    case GroupedRole:
        return row > 0 && m_messages.at(row - 1).value("sender_id").toObject() == m.value("sender_id").toObject();
    }
    return {};
}

QHash<int, QByteArray> MessageModel::roleNames() const
{
    return {{MessageIdRole, "messageId"}, {OutgoingRole, "outgoing"}, {KindRole, "kind"}, {TextRole, "text"},
            {StampRole, "stamp"}, {TimeRole, "time"}, {SenderRole, "sender"}, {SenderToneRole, "senderTone"},
            {EditedRole, "edited"}, {StateRole, "sendState"}, {ReplyIdRole, "replyId"}, {ReplyNameRole, "replyName"},
            {ReplyTextRole, "replyText"}, {ReactionsRole, "reactions"}, {MediaUrlRole, "mediaUrl"},
            {ThumbUrlRole, "thumbUrl"}, {MediaWidthRole, "mediaWidth"}, {MediaHeightRole, "mediaHeight"},
            {DurationRole, "duration"}, {FileIdRole, "fileId"}, {FileNameRole, "fileName"}, {FileSizeRole, "fileSize"},
            {FileUrlRole, "fileUrl"}, {ProgressRole, "progress"}, {WaveformRole, "waveform"}, {ListenedRole, "listened"},
            {GroupedRole, "grouped"}};
}

void MessageModel::sendLocation(double latitude, double longitude, double accuracy)
{
    const QJsonObject where{{"@type", "location"}, {"latitude", latitude}, {"longitude", longitude}, {"horizontal_accuracy", accuracy}};
    if (s_tg->demo()) {
        send({{"@type", "messageLocation"}, {"location", where}}, 0);
        return;
    }
    send({{"@type", "inputMessageLocation"}, {"location", where}, {"live_period", 0}, {"heading", 0}, {"proximity_alert_radius", 0}}, 0);
}
