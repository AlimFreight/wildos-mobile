/*
 *  SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
 *  SPDX-FileCopyrightText: 2026 Wild OS
 *
 *  SPDX-License-Identifier: LGPL-2.0-only
 */

#include "tabsmodel.h"

#include "settings.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#include <ranges>

namespace ranges = std::ranges;

namespace {

QString tabsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/tabs.json");
}

QString thumbnailDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/tabs");
}

} // namespace

TabsModel::TabsModel(QObject *parent)
    : QAbstractListModel(parent)
{
    // Nothing is saved until the initial tabs are known, so a half-set-up
    // model can never overwrite the saved ones.
    m_tabsReadOnly = true;
}

QHash<int, QByteArray> TabsModel::roleNames() const
{
    return {
        {RoleNames::UrlRole, QByteArrayLiteral("pageurl")},
        {RoleNames::TitleRole, QByteArrayLiteral("savedTitle")},
        {RoleNames::ThumbnailRole, QByteArrayLiteral("thumbnail")},
    };
}

QVariant TabsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || size_t(index.row()) >= m_tabs.size()) {
        return {};
    }
    const TabState &t = m_tabs.at(index.row());
    switch (role) {
    case RoleNames::UrlRole: return t.url;
    case RoleNames::TitleRole: return t.title;
    case RoleNames::ThumbnailRole: return t.thumbnail;
    }
    return {};
}

int TabsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_tabs.size());
}

// The tabs open when Browser last closed, then the address another app
// asked to open, if any.
void TabsModel::loadInitialTabs(const QUrl &initialUrl)
{
    if (m_initialTabsLoaded) {
        return;
    }
    if (!m_privateMode && BrowserSettings::instance()->restoreTabs()) {
        loadTabs();
    }
    m_tabsReadOnly = false;
    m_initialTabsLoaded = true;
    if (!initialUrl.isEmpty()) {
        newTab(initialUrl);
    } else if (!m_privateMode && m_tabs.empty()) {
        // The new tab page (NewTabPage.qml) rather than a search engine's.
        newTab(QUrl(QStringLiteral("about:blank")));
    }
}

int TabsModel::currentTab() const
{
    return m_currentTab;
}

void TabsModel::setCurrentTab(int index)
{
    if (index < 0 || size_t(index) >= m_tabs.size() || index == m_currentTab) {
        return;
    }
    m_currentTab = index;
    Q_EMIT currentTabChanged();
    saveTabs();
}

bool TabsModel::loadTabs()
{
    QFile inputFile(tabsFile());
    if (!inputFile.open(QIODevice::ReadOnly)) {
        return false;
    }
    beginResetModel();
    const auto tabsStorage = QJsonDocument::fromJson(inputFile.readAll()).object();
    m_tabs.clear();
    const auto tabs = tabsStorage.value(QLatin1String("tabs")).toArray();
    ranges::transform(tabs, std::back_inserter(m_tabs), [](const QJsonValue &tab) {
        return TabState::fromJson(tab.toObject());
    });
    m_currentTab = qBound(0, tabsStorage.value(QLatin1String("currentTab")).toInt(), qMax(0, int(m_tabs.size()) - 1));
    endResetModel();
    Q_EMIT countChanged();
    Q_EMIT currentTabChanged();
    return true;
}

bool TabsModel::saveTabs() const
{
    if (m_privateMode || m_tabsReadOnly) {
        return false;
    }
    QDir().mkpath(QFileInfo(tabsFile()).absolutePath());
    QSaveFile outputFile(tabsFile());
    if (!outputFile.open(QIODevice::WriteOnly)) {
        return false;
    }
    QJsonArray tabsArray;
    ranges::transform(m_tabs, std::back_inserter(tabsArray), [](const TabState &tab) {
        return tab.toJson();
    });
    const QJsonDocument document({
        {QLatin1String("tabs"), tabsArray},
        {QLatin1String("currentTab"), m_currentTab},
    });
    outputFile.write(document.toJson(QJsonDocument::Compact));
    return outputFile.commit();
}

bool TabsModel::privateMode() const
{
    return m_privateMode;
}

void TabsModel::setPrivateMode(bool privateMode)
{
    m_privateMode = privateMode;
    Q_EMIT privateModeChanged();
}

void TabsModel::newTab(const QUrl &url)
{
    beginInsertRows({}, int(m_tabs.size()), int(m_tabs.size()));
    m_tabs.push_back(TabState(url));
    endInsertRows();
    m_currentTab = int(m_tabs.size()) - 1;
    Q_EMIT countChanged();
    Q_EMIT currentTabChanged();
    saveTabs();
}

void TabsModel::closeTab(int index)
{
    if (index < 0 || size_t(index) >= m_tabs.size()) {
        return;
    }
    if (m_currentTab > index || (m_currentTab == index && index == int(m_tabs.size()) - 1)) {
        m_currentTab = qMax(0, m_currentTab - 1);
    }
    if (!m_privateMode) {
        m_closedTabs.push_back(m_tabs[index]);
        if (m_closedTabs.size() > 20) {
            m_closedTabs.pop_front();
        }
    }
    if (!m_tabs[index].thumbnail.isEmpty() && !m_privateMode) {
        QFile::remove(QUrl(m_tabs[index].thumbnail).toLocalFile());
    }
    beginRemoveRows({}, index, index);
    m_tabs.erase(m_tabs.begin() + index);
    endRemoveRows();
    Q_EMIT countChanged();
    Q_EMIT currentTabChanged();
    saveTabs();
}

void TabsModel::closeAll()
{
    while (!m_tabs.empty()) {
        closeTab(int(m_tabs.size()) - 1);
    }
}

void TabsModel::reopenTab()
{
    if (m_closedTabs.empty()) {
        return;
    }
    beginInsertRows({}, int(m_tabs.size()), int(m_tabs.size()));
    m_tabs.push_back(m_closedTabs.back());
    m_closedTabs.pop_back();
    endInsertRows();
    m_currentTab = int(m_tabs.size()) - 1;
    Q_EMIT countChanged();
    Q_EMIT currentTabChanged();
    saveTabs();
}

void TabsModel::setUrl(int index, const QUrl &url)
{
    if (index < 0 || size_t(index) >= m_tabs.size() || m_tabs[index].url == url) {
        return;
    }
    m_tabs[index].url = url;
    const QModelIndex mindex = createIndex(index, 0);
    Q_EMIT dataChanged(mindex, mindex, {RoleNames::UrlRole});
    saveTabs();
}

void TabsModel::setTitle(int index, const QString &title)
{
    if (index < 0 || size_t(index) >= m_tabs.size() || m_tabs[index].title == title) {
        return;
    }
    m_tabs[index].title = title;
    const QModelIndex mindex = createIndex(index, 0);
    Q_EMIT dataChanged(mindex, mindex, {RoleNames::TitleRole});
    saveTabs();
}

void TabsModel::setThumbnail(int index, const QString &url)
{
    if (index < 0 || size_t(index) >= m_tabs.size()) {
        return;
    }
    if (!m_privateMode && !m_tabs[index].thumbnail.isEmpty() && m_tabs[index].thumbnail != url) {
        QFile::remove(QUrl(m_tabs[index].thumbnail).toLocalFile());
    }
    m_tabs[index].thumbnail = url;
    const QModelIndex mindex = createIndex(index, 0);
    Q_EMIT dataChanged(mindex, mindex, {RoleNames::ThumbnailRole});
    saveTabs();
}

QString TabsModel::thumbnailPath(int index) const
{
    if (m_privateMode || index < 0 || size_t(index) >= m_tabs.size()) {
        return {};
    }
    QDir().mkpath(thumbnailDir());
    // A new name each time, so the image cache never shows an old picture.
    return thumbnailDir() + u'/' + QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".jpg");
}

TabState::TabState(const QUrl &url)
    : url(url)
{
}

TabState TabState::fromJson(const QJsonObject &obj)
{
    TabState tab;
    tab.url = QUrl(obj.value(QStringLiteral("url")).toString());
    tab.title = obj.value(QStringLiteral("title")).toString();
    tab.thumbnail = obj.value(QStringLiteral("thumbnail")).toString();
    return tab;
}

QJsonObject TabState::toJson() const
{
    return {
        {QStringLiteral("url"), url.toString()},
        {QStringLiteral("title"), title},
        {QStringLiteral("thumbnail"), thumbnail},
    };
}
