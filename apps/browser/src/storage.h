// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2020 Rinigus <rinigus.git@gmail.com>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Angelfish's DBManager, BrowserManager and BookmarksHistoryModel
// (lib/dbmanager.h, lib/browsermanager.h, lib/bookmarkshistorymodel.h):
// the same SQLite schema and queries, without FutureSQL and QCoro, which
// are not on the phone. The queries are small and local, so they run on
// the UI thread. Private tabs never write here.

#include <QAbstractListModel>
#include <QObject>
#include <QVariantMap>
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

class Storage : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    static Storage *instance();
    static Storage *create(QQmlEngine *, QJSEngine *) { return instance(); }

    Q_INVOKABLE void addBookmark(const QString &url, const QString &title);
    Q_INVOKABLE void removeBookmark(const QString &url);
    Q_INVOKABLE bool isBookmarked(const QString &url) const;
    Q_INVOKABLE void addToHistory(const QString &url, const QString &title);
    Q_INVOKABLE void removeFromHistory(const QString &url);
    Q_INVOKABLE void clearHistory();

    QList<QVariantMap> query(bool bookmarks, bool history, const QString &filter, int limit) const;

signals:
    void changed(const QString &table);

private:
    explicit Storage(QObject *parent = nullptr);
    void addRecord(const QString &table, const QString &url, const QString &title);
    void removeRecord(const QString &table, const QString &url);
    void trimHistory();
};

class BookmarksHistoryModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool bookmarks MEMBER m_bookmarks NOTIFY changed)
    Q_PROPERTY(bool history MEMBER m_history NOTIFY changed)
    Q_PROPERTY(QString filter MEMBER m_filter NOTIFY changed)
    Q_PROPERTY(int limit MEMBER m_limit NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { UrlRole = Qt::UserRole + 1, TitleRole, WhenRole, BookmarkRole };
    explicit BookmarksHistoryModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(m_rows.size()); }

signals:
    void changed();
    void countChanged();

private:
    void fetch();
    bool m_bookmarks = false;
    bool m_history = false;
    QString m_filter;
    int m_limit = 1000;
    QList<QVariantMap> m_rows;
};
