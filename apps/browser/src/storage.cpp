// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2020 Rinigus <rinigus.git@gmail.com>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "storage.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTimer>

namespace {

constexpr int MAX_BROWSER_HISTORY_SIZE = 3000;

QSqlDatabase db()
{
    return QSqlDatabase::database(QStringLiteral("browser"));
}

QString when(qint64 lastVisited)
{
    const QDateTime t = QDateTime::fromSecsSinceEpoch(lastVisited);
    const QDate today = QDate::currentDate();
    if (t.date() == today) {
        return QLocale().toString(t.time(), QStringLiteral("HH:mm"));
    }
    if (t.date() == today.addDays(-1)) {
        return QObject::tr("Yesterday");
    }
    if (t.date().daysTo(today) < 7) {
        return QLocale().dayName(t.date().dayOfWeek());
    }
    return QLocale().toString(t.date(), QStringLiteral("d MMM"));
}

} // namespace

Storage::Storage(QObject *parent)
    : QObject(parent)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    QSqlDatabase d = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("browser"));
    d.setDatabaseName(dir + QStringLiteral("/browser.sqlite"));
    if (!d.open()) {
        qWarning("browser: cannot open the history database: %s", qPrintable(d.lastError().text()));
        return;
    }
    // Angelfish's migration 2022-08-14-223019_init, unchanged.
    QFile init(QStringLiteral(":/migrations/init.sql"));
    init.open(QIODevice::ReadOnly);
    for (const QString &statement : QString::fromUtf8(init.readAll()).split(u';', Qt::SkipEmptyParts)) {
        QString s = statement;
        s.remove(QRegularExpression(QStringLiteral("--[^\n]*")));
        if (!s.trimmed().isEmpty()) {
            QSqlQuery(d).exec(s);
        }
    }
    trimHistory();
}

Storage *Storage::instance()
{
    static Storage *s = new Storage;
    return s;
}

void Storage::trimHistory()
{
    QSqlQuery q(db());
    q.prepare(QStringLiteral("DELETE FROM history WHERE rowid NOT IN (SELECT rowid FROM history "
                             "ORDER BY lastVisited DESC LIMIT ?)"));
    q.addBindValue(MAX_BROWSER_HISTORY_SIZE);
    q.exec();
}

void Storage::addRecord(const QString &table, const QString &url, const QString &title)
{
    if (url.isEmpty() || url == u"about:blank" || url.startsWith(u"data:")) {
        return;
    }
    QSqlQuery q(db());
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO %1 (url, title, lastVisited) VALUES (?, ?, ?)").arg(table));
    q.addBindValue(url);
    q.addBindValue(title);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.exec();
    emit changed(table);
}

void Storage::removeRecord(const QString &table, const QString &url)
{
    QSqlQuery q(db());
    q.prepare(QStringLiteral("DELETE FROM %1 WHERE url = ?").arg(table));
    q.addBindValue(url);
    q.exec();
    emit changed(table);
}

void Storage::addBookmark(const QString &url, const QString &title) { addRecord(QStringLiteral("bookmarks"), url, title); }
void Storage::removeBookmark(const QString &url) { removeRecord(QStringLiteral("bookmarks"), url); }
void Storage::addToHistory(const QString &url, const QString &title) { addRecord(QStringLiteral("history"), url, title); }
void Storage::removeFromHistory(const QString &url) { removeRecord(QStringLiteral("history"), url); }

void Storage::clearHistory()
{
    QSqlQuery(db()).exec(QStringLiteral("DELETE FROM history"));
    emit changed(QStringLiteral("history"));
}

bool Storage::isBookmarked(const QString &url) const
{
    QSqlQuery q(db());
    q.prepare(QStringLiteral("SELECT COUNT(url) > 0 FROM bookmarks WHERE url = ?"));
    q.addBindValue(url);
    return q.exec() && q.next() && q.value(0).toBool();
}

QList<QVariantMap> Storage::query(bool bookmarks, bool history, const QString &filter, int limit) const
{
    QSqlQuery q(db());
    if (bookmarks && history) {
        // Angelfish's union: bookmarks first, then by when last visited, one
        // row per address.
        q.prepare(QStringLiteral("SELECT url, title, MAX(lastVisited), MAX(bkm) "
                                 "FROM (SELECT url, title, lastVisited, 1 AS bkm FROM bookmarks "
                                 "UNION SELECT url, title, lastVisited, 0 AS bkm FROM history) "
                                 "WHERE url LIKE '%' || ? || '%' OR title LIKE '%' || ? || '%' "
                                 "GROUP BY url ORDER BY MAX(bkm) DESC, MAX(lastVisited) DESC LIMIT %1")
                      .arg(limit));
    } else {
        q.prepare(QStringLiteral("SELECT url, title, lastVisited, %2 FROM %1 "
                                 "WHERE url LIKE '%' || ? || '%' OR title LIKE '%' || ? || '%' "
                                 "ORDER BY lastVisited DESC LIMIT %3")
                      .arg(bookmarks ? QStringLiteral("bookmarks") : QStringLiteral("history"))
                      .arg(bookmarks ? 1 : 0)
                      .arg(limit));
    }
    // A null QString binds as NULL, and NULL in the LIKE matches nothing
    // (Angelfish hit the same: "No clue why this works").
    const QString f = filter.isNull() ? QStringLiteral("") : filter;
    q.addBindValue(f);
    q.addBindValue(f);
    QList<QVariantMap> out;
    if (!q.exec()) {
        qWarning("browser: history query failed: %s", qPrintable(q.lastError().text()));
        return out;
    }
    while (q.next()) {
        out << QVariantMap{{"url", q.value(0)}, {"title", q.value(1)},
                           {"when", when(q.value(2).toLongLong())}, {"bookmark", q.value(3).toBool()}};
    }
    return out;
}

BookmarksHistoryModel::BookmarksHistoryModel(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(Storage::instance(), &Storage::changed, this, &BookmarksHistoryModel::fetch);
    connect(this, &BookmarksHistoryModel::changed, this, &BookmarksHistoryModel::fetch, Qt::QueuedConnection);
}

void BookmarksHistoryModel::fetch()
{
    if (!m_bookmarks && !m_history) {
        return;
    }
    beginResetModel();
    m_rows = Storage::instance()->query(m_bookmarks, m_history, m_filter, m_limit);
    endResetModel();
    emit countChanged();
}

int BookmarksHistoryModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant BookmarksHistoryModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) {
        return {};
    }
    const QVariantMap &r = m_rows.at(index.row());
    switch (role) {
    case UrlRole: return r.value("url");
    case TitleRole: return r.value("title");
    case WhenRole: return r.value("when");
    case BookmarkRole: return r.value("bookmark");
    }
    return {};
}

QHash<int, QByteArray> BookmarksHistoryModel::roleNames() const
{
    return {{UrlRole, "url"}, {TitleRole, "title"}, {WhenRole, "when"}, {BookmarkRole, "bookmark"}};
}
