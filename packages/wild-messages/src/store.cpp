#include "store.h"
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonArray>

#include <QDir>
#include <algorithm>
#include <QFile>
#include <QLocale>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>

Store::Store(bool demo, QObject *parent)
    : QObject(parent)
{
    s_instance = this;
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "messages");
    if (demo) {
        db.setDatabaseName(":memory:");
    } else {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/wildos/messages";
        QDir().mkpath(dir);
        QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        db.setDatabaseName(dir + "/messages.db");
    }
    if (!db.open()) {
        qWarning("messages: cannot open the store: %s", qPrintable(db.lastError().text()));
        return;
    }
    QSqlQuery q(db);
    q.exec("PRAGMA journal_mode=WAL");
    q.exec("CREATE TABLE IF NOT EXISTS threads (id INTEGER PRIMARY KEY, number TEXT UNIQUE NOT NULL, "
           "name TEXT, updated INTEGER NOT NULL DEFAULT 0, unread INTEGER NOT NULL DEFAULT 0)");
    q.exec("CREATE TABLE IF NOT EXISTS messages (id INTEGER PRIMARY KEY, thread INTEGER NOT NULL, "
           "outgoing INTEGER NOT NULL, body TEXT NOT NULL, time INTEGER NOT NULL, state TEXT NOT NULL)");
    q.exec("CREATE INDEX IF NOT EXISTS messages_thread ON messages (thread, time)");
    // A text still "sending" from a run that ended (a restart, a crash, the
    // phone turned off) has nothing waiting on it any more: offer the retry.
    q.exec("UPDATE messages SET state = 'failed' WHERE state = 'sending'");
    if (demo) {
        seedDemo();
    }
}

void Store::seedDemo()
{
    // Demo mode only: the prototype's conversations, never written to disk.
    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime today938(now.date(), QTime(9, 38));
    struct M { bool out; const char *text; QDateTime t; };
    const QList<QPair<QStringList, QList<M>>> threads = {
        {{"Sam", "+447700900001"}, {{true, "Are we still on for lunch?", today938},
                                    {false, "Yes! Running ten minutes late, save me a seat", today938.addSecs(40)},
                                    {true, "No rush. Window table", today938.addSecs(80)}}},
        {{"Ana", "+447700900002"}, {{false, "Photos from Saturday are up", QDateTime(now.date(), QTime(8, 12))}}},
        {{"Team catch-up", "+447700900004"}, {{false, "Jo: I'll bring the slides", now.addDays(-1)}}},
        {{"Jo", "+447700900003"}, {{true, "Try turning it off and on again", now.addDays(-5)},
                                   {false, "Thanks, that worked", now.addDays(-5).addSecs(300)}}},
    };
    for (const auto &[who, msgs] : threads) {
        const int t = threadFor(who[1]);
        QSqlQuery q(db());
        q.prepare("UPDATE threads SET name = ? WHERE id = ?");
        q.addBindValue(who[0]);
        q.addBindValue(t);
        q.exec();
        for (const M &m : msgs) {
            addMessage(t, m.out, QString::fromUtf8(m.text), m.t, m.out ? "sent" : "received");
        }
    }
    markRead(threadFor("+447700900001"));
}

int Store::threadFor(const QString &number)
{
    QSqlQuery q(db());
    q.prepare("SELECT id FROM threads WHERE number = ?");
    q.addBindValue(number);
    if (q.exec() && q.next()) {
        return q.value(0).toInt();
    }
    q.prepare("INSERT INTO threads (number, updated) VALUES (?, ?)");
    q.addBindValue(number);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    if (!q.exec()) {
        return -1;
    }
    emit threadsChanged();
    return q.lastInsertId().toInt();
}

QString Store::name(int thread) const
{
    QSqlQuery q(db());
    q.prepare("SELECT COALESCE(NULLIF(name, ''), number) FROM threads WHERE id = ?");
    q.addBindValue(thread);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}

QString Store::number(int thread) const
{
    QSqlQuery q(db());
    q.prepare("SELECT number FROM threads WHERE id = ?");
    q.addBindValue(thread);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}

void Store::markRead(int thread)
{
    QSqlQuery q(db());
    q.prepare("UPDATE threads SET unread = 0 WHERE id = ? AND unread > 0");
    q.addBindValue(thread);
    if (q.exec() && q.numRowsAffected() > 0) {
        emit threadsChanged();
    }
}

void Store::deleteThread(int thread)
{
    QSqlQuery q(db());
    q.prepare("DELETE FROM messages WHERE thread = ?");
    q.addBindValue(thread);
    q.exec();
    q.prepare("DELETE FROM threads WHERE id = ?");
    q.addBindValue(thread);
    q.exec();
    emit threadsChanged();
}

int Store::addMessage(int thread, bool outgoing, const QString &body, const QDateTime &time, const QString &state)
{
    QSqlQuery q(db());
    q.prepare("INSERT INTO messages (thread, outgoing, body, time, state) VALUES (?, ?, ?, ?, ?)");
    q.addBindValue(thread);
    q.addBindValue(outgoing ? 1 : 0);
    q.addBindValue(body);
    q.addBindValue(time.toSecsSinceEpoch());
    q.addBindValue(state);
    if (!q.exec()) {
        return -1;
    }
    const int id = q.lastInsertId().toInt();
    q.prepare(outgoing ? "UPDATE threads SET updated = MAX(updated, ?) WHERE id = ?"
                       : "UPDATE threads SET updated = MAX(updated, ?), unread = unread + 1 WHERE id = ?");
    q.addBindValue(time.toSecsSinceEpoch());
    q.addBindValue(thread);
    q.exec();
    emit messagesChanged(thread);
    emit threadsChanged();
    emit messageAdded(id);
    return id;
}

void Store::setState(int message, const QString &state)
{
    QSqlQuery q(db());
    q.prepare("UPDATE messages SET state = ? WHERE id = ?");
    q.addBindValue(state);
    q.addBindValue(message);
    q.exec();
    q.prepare("SELECT thread FROM messages WHERE id = ?");
    q.addBindValue(message);
    if (q.exec() && q.next()) {
        emit messagesChanged(q.value(0).toInt());
    }
}

QString Store::shortTime(const QDateTime &t)
{
    const QDateTime now = QDateTime::currentDateTime();
    const QLocale locale;
    if (t.secsTo(now) < 60) return tr("now");
    if (t.date() == now.date()) return locale.toString(t.time(), "HH:mm");
    if (t.date() == now.date().addDays(-1)) return tr("Yesterday");
    if (t.date() > now.date().addDays(-7)) return locale.standaloneDayName(t.date().dayOfWeek());
    if (t.date().year() == now.date().year()) return locale.toString(t.date(), "d MMM");
    return locale.toString(t.date(), "d MMM yyyy");
}

ThreadModel::ThreadModel(Store *store, QObject *parent)
    : QAbstractListModel(parent)
    , m_store(store)
{
    connect(store, &Store::threadsChanged, this, &ThreadModel::reload);
    reload();
}

void ThreadModel::setFilter(const QString &f)
{
    if (f == m_filter) return;
    m_filter = f;
    emit filterChanged();
    reload();
}

void ThreadModel::reload()
{
    beginResetModel();
    m_rows.clear();
    QSqlQuery q(m_store->db());
    q.exec("SELECT t.id, COALESCE(NULLIF(t.name, ''), t.number), t.number, t.unread, "
           "(SELECT body FROM messages m WHERE m.thread = t.id ORDER BY time DESC, id DESC LIMIT 1), "
           "(SELECT outgoing FROM messages m WHERE m.thread = t.id ORDER BY time DESC, id DESC LIMIT 1), "
           "(SELECT MAX(time) FROM messages m WHERE m.thread = t.id) "
           "FROM threads t WHERE EXISTS (SELECT 1 FROM messages m WHERE m.thread = t.id) "
           "ORDER BY t.updated DESC");
    const QString f = m_filter.trimmed();
    while (q.next()) {
        Row r;
        r.id = q.value(0).toInt();
        r.name = q.value(1).toString();
        r.number = q.value(2).toString();
        r.unread = q.value(3).toInt();
        r.last = (q.value(5).toInt() ? tr("You: ") : QString()) + q.value(4).toString();
        r.time = QDateTime::fromSecsSinceEpoch(q.value(6).toLongLong());
        if (!f.isEmpty() && !r.name.contains(f, Qt::CaseInsensitive) && !r.number.contains(f)
            && !r.last.contains(f, Qt::CaseInsensitive)) {
            continue;
        }
        m_rows.append(r);
    }
    endResetModel();
    emit countChanged();
}

int ThreadModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant ThreadModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const Row &r = m_rows.at(index.row());
    switch (role) {
    case IdRole: return r.id;
    case NameRole: return r.name;
    case NumberRole: return r.number;
    case LastRole: return r.last;
    case TimeRole: return Store::shortTime(r.time);
    case UnreadRole: return r.unread;
    }
    return {};
}

QHash<int, QByteArray> ThreadModel::roleNames() const
{
    return {{IdRole, "threadId"}, {NameRole, "name"}, {NumberRole, "number"},
            {LastRole, "last"}, {TimeRole, "time"}, {UnreadRole, "unread"}};
}

MessageModel::MessageModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_store(Store::instance())
{
    connect(m_store, &Store::messagesChanged, this, [this](int t) {
        if (t == m_thread) reload();
    });
}

void MessageModel::setThread(int t)
{
    if (t == m_thread) return;
    m_thread = t;
    emit threadChanged();
    reload();
}

void MessageModel::reload()
{
    beginResetModel();
    m_rows.clear();
    QSqlQuery q(m_store->db());
    q.prepare("SELECT id, body, outgoing, state, time FROM messages WHERE thread = ? ORDER BY time, id");
    q.addBindValue(m_thread);
    q.exec();
    QDateTime previous;
    const QLocale locale;
    while (q.next()) {
        Row r;
        r.id = q.value(0).toInt();
        r.body = q.value(1).toString();
        r.outgoing = q.value(2).toInt();
        r.state = q.value(3).toString();
        r.time = QDateTime::fromSecsSinceEpoch(q.value(4).toLongLong());
        // A time line ("Today 09:38") over the first message after a gap.
        if (!previous.isValid() || previous.secsTo(r.time) > 30 * 60) {
            const QString day = r.time.date() == QDate::currentDate() ? tr("Today")
                : r.time.date() == QDate::currentDate().addDays(-1) ? tr("Yesterday")
                : Store::shortTime(r.time);
            r.stamp = day + " " + locale.toString(r.time.time(), "HH:mm");
        }
        previous = r.time;
        m_rows.append(r);
    }
    // Newest first: the conversation is laid out from the bottom up.
    std::reverse(m_rows.begin(), m_rows.end());
    endResetModel();
    emit countChanged();
}

int MessageModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant MessageModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const Row &r = m_rows.at(index.row());
    switch (role) {
    case BodyRole: return r.body;
    case OutgoingRole: return r.outgoing;
    case StateRole: return r.state;
    case StampRole: return r.stamp;
    case IdRole: return r.id;
    }
    return {};
}

QHash<int, QByteArray> MessageModel::roleNames() const
{
    return {{BodyRole, "body"}, {OutgoingRole, "outgoing"}, {StateRole, "sendState"},
            {StampRole, "stamp"}, {IdRole, "messageId"}};
}

bool Store::looksLikeCode(const QString &text)
{
    static const QRegularExpression digits(QStringLiteral("(?<![\\d+])\\d{4,8}(?!\\d)"));
    static const QRegularExpression words(QStringLiteral("\\b(code|passcode|otp|pin|verification|verify|one[- ]time|2fa|login|sign[- ]in|security)\\b"),
                                          QRegularExpression::CaseInsensitiveOption);
    return digits.match(text).hasMatch() && words.match(text).hasMatch();
}

namespace {
QJsonObject linkRow(const QSqlQuery &q)
{
    // id, thread, outgoing, body, time, number, read, name
    const QString body = q.value(3).toString();
    QJsonObject address{{"address", q.value(5).toString()}};
    if (!q.value(7).toString().isEmpty()) {
        address.insert("name", q.value(7).toString());
    }
    // Protocol v1 (Texts): sensitive is always there, true for a code.
    return QJsonObject{{"event", 1}, {"_id", q.value(0).toInt()}, {"thread_id", q.value(1).toInt()},
                       {"type", q.value(2).toInt() ? 2 : 1}, {"body", body},
                       {"date", q.value(4).toLongLong() * 1000}, {"read", q.value(6).toInt() != 0},
                       {"addresses", QJsonArray{address}}, {"sub_id", -1}, {"sensitive", Store::looksLikeCode(body)}};
}

const char *LINK_SELECT = "SELECT m.id, m.thread, m.outgoing, m.body, m.time, t.number, "
                          "CASE WHEN m.outgoing = 1 OR t.unread = 0 THEN 1 ELSE 0 END, t.name "
                          "FROM messages m JOIN threads t ON t.id = m.thread ";

QString json(const QJsonArray &a)
{
    return QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact));
}
} // namespace

QJsonObject Store::linkMessage(int message) const
{
    QSqlQuery q(db());
    q.prepare(QString::fromLatin1(LINK_SELECT) + "WHERE m.id = ?");
    q.addBindValue(message);
    return q.exec() && q.next() ? linkRow(q) : QJsonObject();
}

QString Store::linkConversations() const
{
    QJsonArray out;
    QSqlQuery q(db());
    q.exec(QString::fromLatin1(LINK_SELECT)
           + "WHERE m.id = (SELECT id FROM messages WHERE thread = m.thread ORDER BY time DESC, id DESC LIMIT 1) "
             "ORDER BY m.time DESC");
    while (q.next()) {
        out.append(linkRow(q));
    }
    return json(out);
}

QString Store::linkThread(int thread, qint64 beforeMs, int count) const
{
    QJsonArray out;
    QSqlQuery q(db());
    q.prepare(QString::fromLatin1(LINK_SELECT) + "WHERE m.thread = ? AND (? <= 0 OR m.time * 1000 < ?) "
                                                 "ORDER BY m.time DESC, m.id DESC LIMIT ?");
    q.addBindValue(thread);
    q.addBindValue(beforeMs);
    q.addBindValue(beforeMs);
    q.addBindValue(qBound(1, count, 500));
    if (q.exec()) {
        while (q.next()) {
            out.append(linkRow(q));
        }
    }
    return json(out);
}
