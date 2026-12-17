/*
 *  SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
 *  SPDX-FileCopyrightText: 2026 Wild OS
 *
 *  SPDX-License-Identifier: LGPL-2.0-only
 */

#pragma once

// KDE Angelfish's TabsModel (lib/tabsmodel.h). Wild OS changes: no desktop
// and developer tool state, a thumbnail per tab for the tab cards, and the
// file kept in the app's own home. Private tabs are a second model with
// privateMode set; they are never written anywhere.

#include <QAbstractListModel>
#include <QString>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <list>

class QJsonObject;

class TabState
{
public:
    static TabState fromJson(const QJsonObject &obj);
    QJsonObject toJson() const;
    TabState() = default;
    explicit TabState(const QUrl &url);
    bool operator==(const TabState &other) const = default;

    QUrl url;
    QString title;
    QString thumbnail;
};

class TabsModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int currentTab READ currentTab WRITE setCurrentTab NOTIFY currentTabChanged)
    Q_PROPERTY(bool privateMode READ privateMode WRITE setPrivateMode NOTIFY privateModeChanged REQUIRED)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    QML_ELEMENT

    enum RoleNames { UrlRole = Qt::UserRole + 1, TitleRole, ThumbnailRole };

public:
    explicit TabsModel(QObject *parent = nullptr);

    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int count() const { return int(m_tabs.size()); }

    int currentTab() const;
    void setCurrentTab(int index);

    Q_INVOKABLE void loadInitialTabs(const QUrl &initialUrl);
    Q_INVOKABLE void newTab(const QUrl &url);
    Q_INVOKABLE void closeTab(int index);
    Q_INVOKABLE void closeAll();
    Q_INVOKABLE void reopenTab();
    Q_INVOKABLE void setUrl(int index, const QUrl &url);
    Q_INVOKABLE void setTitle(int index, const QString &title);
    Q_INVOKABLE void setThumbnail(int index, const QString &url);
    // Where to save tab index's picture for the tab cards. Empty for private
    // tabs, whose pictures stay in memory.
    Q_INVOKABLE QString thumbnailPath(int index) const;

    bool privateMode() const;
    void setPrivateMode(bool privateMode);

Q_SIGNALS:
    void currentTabChanged();
    void privateModeChanged();
    void countChanged();

protected:
    bool loadTabs();
    bool saveTabs() const;

private:
    int m_currentTab = 0;
    std::vector<TabState> m_tabs{};
    std::list<TabState> m_closedTabs{};
    bool m_privateMode = false;
    bool m_tabsReadOnly = false;
    bool m_initialTabsLoaded = false;
};
