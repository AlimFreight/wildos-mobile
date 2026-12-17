#include "chatlist.h"

#include "telegram.h"

#include <QDateTime>
#include <QJsonArray>
#include <QLocale>

#include <algorithm>

Telegram *ChatListModel::s_tg = nullptr;

namespace {
QString type(const QJsonObject &o) { return o.value("@type").toString(); }
qint64 i64(const QJsonValue &v) { return v.isString() ? v.toString().toLongLong() : v.toInteger(); }
}

ChatListModel::ChatListModel(QObject *parent)
    : QAbstractListModel(parent)
{
    m_rebuild.setSingleShot(true);
    m_rebuild.setInterval(0);
    connect(&m_rebuild, &QTimer::timeout, this, &ChatListModel::rebuild);
    m_searchDelay.setSingleShot(true);
    m_searchDelay.setInterval(250);
    connect(&m_searchDelay, &QTimer::timeout, this, &ChatListModel::search);
    connect(s_tg, &Telegram::chatPositionChanged, &m_rebuild, qOverload<>(&QTimer::start));
    auto changed = [this](qint64 id) {
        const QList<qint64> &list = m_query.isEmpty() ? m_ids : m_results;
        const int row = list.indexOf(id);
        if (row >= 0) emit dataChanged(index(row), index(row));
    };
    connect(s_tg, &Telegram::chatChanged, this, changed);
    connect(s_tg, &Telegram::typingChanged, this, changed);
    connect(s_tg, &Telegram::fileChanged, this, [this] {
        if (rowCount() > 0) emit dataChanged(index(0), index(rowCount() - 1), {PhotoRole});
    });
    connect(s_tg, &Telegram::userChanged, this, [this] {
        if (rowCount() > 0) emit dataChanged(index(0), index(rowCount() - 1), {TitleRole, SenderRole});
    });
    rebuild();
}

QJsonObject ChatListModel::listObject() const
{
    if (m_archive) return {{"@type", "chatListArchive"}};
    if (m_folder) return {{"@type", "chatListFolder"}, {"chat_folder_id", m_folder}};
    return {{"@type", "chatListMain"}};
}

qint64 ChatListModel::order(qint64 chatId, bool *pinned) const
{
    const QJsonObject want = listObject();
    for (const QJsonValue &v : s_tg->chatJson(chatId).value("positions").toArray()) {
        const QJsonObject p = v.toObject();
        const QJsonObject l = p.value("list").toObject();
        if (type(l) == type(want) && l.value("chat_folder_id").toInt() == want.value("chat_folder_id").toInt()) {
            if (pinned) *pinned = p.value("is_pinned").toBool();
            return i64(p.value("order"));
        }
    }
    return 0;
}

void ChatListModel::rebuild()
{
    QList<std::pair<qint64, qint64>> sorted;
    for (qint64 id : s_tg->chatIds()) {
        const qint64 o = order(id);
        if (o) sorted.append({o, id});
    }
    // TDLib's order already puts pinned chats first.
    std::sort(sorted.begin(), sorted.end(), [](auto a, auto b) { return a.first > b.first; });
    QList<qint64> ids;
    for (auto &p : sorted) ids.append(p.second);
    if (!m_query.isEmpty()) {
        m_ids = ids;
        return;
    }
    if (ids == m_ids) return;
    if (QSet<qint64>(ids.begin(), ids.end()) == QSet<qint64>(m_ids.begin(), m_ids.end())) {
        emit layoutAboutToBeChanged();
        const QModelIndexList old = persistentIndexList();
        QModelIndexList now;
        for (const QModelIndex &i : old) now.append(index(ids.indexOf(m_ids.at(i.row()))));
        m_ids = ids;
        changePersistentIndexList(old, now);
        emit layoutChanged();
        return;
    }
    beginResetModel();
    m_ids = ids;
    endResetModel();
    emit countChanged();
}

void ChatListModel::setArchive(bool a)
{
    if (a == m_archive) return;
    m_archive = a;
    beginResetModel();
    m_ids.clear();
    endResetModel();
    rebuild();
    emit archiveChanged();
}

void ChatListModel::setFolderId(int f)
{
    if (f == m_folder) return;
    m_folder = f;
    beginResetModel();
    m_ids.clear();
    endResetModel();
    rebuild();
    emit folderIdChanged();
    emit countChanged();
    loadMore();
}

void ChatListModel::setQuery(const QString &q)
{
    if (q == m_query) return;
    const bool wasSearching = !m_query.isEmpty();
    m_query = q;
    emit queryChanged();
    if (q.isEmpty()) {
        m_searchDelay.stop();
        m_searchSerial++;
        m_searching = false;
        emit searchingChanged();
        beginResetModel();
        m_results.clear();
        endResetModel();
        m_ids.clear();
        rebuild();
        emit countChanged();
        return;
    }
    if (!wasSearching) {
        beginResetModel();
        m_results.clear();
        endResetModel();
    }
    m_searchDelay.start();
}

// The chats the person is in first (TDLib searches their titles and the
// people in them), then public chats and channels found on the server.
void ChatListModel::search()
{
    const int serial = ++m_searchSerial;
    const QString q = m_query;
    if (s_tg->demo()) {
        QList<qint64> found;
        for (qint64 id : m_ids) {
            if (s_tg->chatTitle(id).contains(q, Qt::CaseInsensitive)) found.append(id);
        }
        beginResetModel();
        m_results = found;
        endResetModel();
        emit countChanged();
        return;
    }
    m_searching = true;
    emit searchingChanged();
    auto apply = [this, serial](const QJsonObject &r, bool append) {
        if (serial != m_searchSerial) return;
        QList<qint64> found = append ? m_results : QList<qint64>{};
        for (const QJsonValue &v : r.value("chat_ids").toArray()) {
            const qint64 id = i64(v);
            if (!found.contains(id)) found.append(id);
        }
        beginResetModel();
        m_results = found;
        endResetModel();
        emit countChanged();
    };
    s_tg->td()->send({{"@type", "searchChats"}, {"query", q}, {"limit", 50}}, [this, apply, q, serial](const QJsonObject &r) {
        apply(r, false);
        if (serial != m_searchSerial) return;
        s_tg->td()->send({{"@type", "searchChatsOnServer"}, {"query", q}, {"limit", 50}}, [this, apply, serial](const QJsonObject &r2) {
            apply(r2, true);
            if (serial != m_searchSerial) return;
            m_searching = false;
            emit searchingChanged();
        });
    });
}

void ChatListModel::loadMore()
{
    if (s_tg->demo() || !m_query.isEmpty()) return;
    s_tg->td()->send({{"@type", "loadChats"}, {"chat_list", listObject()}, {"limit", 40}});
}

int ChatListModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) return 0;
    return m_query.isEmpty() ? m_ids.size() : m_results.size();
}

QString ChatListModel::timeText(qint64 secs) const
{
    if (!secs) return {};
    const QDateTime t = QDateTime::fromSecsSinceEpoch(secs);
    const QDate today = QDate::currentDate();
    if (t.date() == today) return t.toString("HH:mm");
    if (t.date() == today.addDays(-1)) return tr("Yesterday");
    if (t.date().daysTo(today) < 7) return QLocale().dayName(t.date().dayOfWeek(), QLocale::ShortFormat);
    return QLocale().toString(t.date(), "d MMM");
}

QVariant ChatListModel::data(const QModelIndex &index, int role) const
{
    const QList<qint64> &list = m_query.isEmpty() ? m_ids : m_results;
    if (!index.isValid() || index.row() >= list.size()) return {};
    const qint64 id = list.at(index.row());
    const QJsonObject c = s_tg->chatJson(id);
    const QJsonObject last = c.value("last_message").toObject();
    switch (role) {
    case ChatIdRole: return id;
    case TitleRole: return s_tg->chatTitle(id);
    case LastRole: {
        const QJsonObject draft = c.value("draft_message").toObject();
        if (!draft.isEmpty()) return draft.value("input_message_text").toObject().value("text").toObject().value("text").toString();
        return s_tg->preview(last).simplified();
    }
    case DraftRole: return !c.value("draft_message").toObject().isEmpty();
    case SenderRole: {
        if (last.isEmpty() || s_tg->chatKind(id) == u"channel") return QString();
        if (last.value("is_outgoing").toBool()) return tr("You");
        if (s_tg->chatKind(id) != u"group") return QString();
        return s_tg->senderName(last.value("sender_id").toObject()).section(' ', 0, 0);
    }
    case TimeRole: return timeText(last.value("date").toInteger());
    case UnreadRole: return c.value("unread_count").toInt() + (c.value("is_marked_as_unread").toBool() ? 1 : 0);
    case MentionsRole: return c.value("unread_mention_count").toInt();
    case PinnedRole: {
        bool pinned = false;
        order(id, &pinned);
        return pinned && m_query.isEmpty();
    }
    case MutedRole: return s_tg->chatMuted(id);
    case KindRole: return s_tg->chatKind(id);
    case PhotoRole: return const_cast<Telegram *>(s_tg)->chatPhoto(id);
    case OutgoingRole: return last.value("is_outgoing").toBool();
    case ReadRole: return i64(last.value("id")) <= i64(c.value("last_read_outbox_message_id"));
    case TypingRole: return s_tg->typingText(id);
    }
    return {};
}

QHash<int, QByteArray> ChatListModel::roleNames() const
{
    return {{ChatIdRole, "chatId"}, {TitleRole, "title"}, {LastRole, "last"}, {TimeRole, "time"},
            {UnreadRole, "unread"}, {MentionsRole, "mentions"}, {PinnedRole, "pinned"}, {MutedRole, "muted"},
            {KindRole, "kind"}, {PhotoRole, "photo"}, {OutgoingRole, "outgoing"}, {ReadRole, "read"},
            {TypingRole, "typing"}, {DraftRole, "draft"}, {SenderRole, "sender"}};
}
