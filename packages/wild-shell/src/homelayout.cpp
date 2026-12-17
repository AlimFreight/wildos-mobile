#include "homelayout.h"
#include "style.h"

#include <QSettings>

static const QStringList kDefaultWidgets = {"weather", "favourites", "media", "timer"};

HomeLayout::HomeLayout(QObject *parent)
    : QObject(parent)
    , m_path(Style::configDir() + "/home.conf")
{
    QSettings s(m_path, QSettings::IniFormat);
    m_saved = s.contains("pages");
    // Each page is one string of space-separated desktop ids, one per grid
    // cell in reading order, "-" for an empty cell (apps keep the cell they
    // were put in, as on Android): QSettings would otherwise turn a list of
    // lists into something unreadable.
    for (const QString &page : s.value("pages").toStringList()) {
        QStringList cells = page.split(' ', Qt::SkipEmptyParts);
        for (QString &cell : cells) {
            if (cell == QLatin1String("-")) {
                cell.clear();
            }
        }
        m_pages.append(cells);
    }
    m_dockSaved = s.contains("dock");
    m_dock = s.value("dock").toString().split(' ', Qt::SkipEmptyParts);
    for (QString &cell : m_dock) {
        if (cell == QLatin1String("-")) {
            cell.clear();
        }
    }
    m_widgets = s.value("widgets", kDefaultWidgets).toStringList();
    m_newApps = s.value("newApps").toStringList();
}

QVariantMap HomeLayout::appsChanged(const QStringList &installed)
{
    QSettings s(m_path, QSettings::IniFormat);
    QStringList added, removed;
    if (s.contains("knownApps")) {
        const QStringList known = s.value("knownApps").toStringList();
        for (const QString &id : installed) {
            if (!known.contains(id)) {
                added.append(id);
            }
        }
        for (const QString &id : known) {
            if (!installed.contains(id)) {
                removed.append(id);
            }
        }
    }
    // A one-item list would be written as a plain string; an empty one
    // must still count as recorded.
    s.setValue("knownApps", installed.isEmpty() ? QVariant(QStringList{""}) : QVariant(installed));
    if (!removed.isEmpty()) {
        const qsizetype before = m_newApps.size();
        for (const QString &id : removed) {
            m_newApps.removeAll(id);
        }
        if (m_newApps.size() != before) {
            s.setValue("newApps", m_newApps);
            emit newAppsChanged();
        }
    }
    return {{"added", added}, {"removed", removed}};
}

void HomeLayout::markNew(const QStringList &ids)
{
    bool any = false;
    for (const QString &id : ids) {
        if (!id.isEmpty() && !m_newApps.contains(id)) {
            m_newApps.append(id);
            any = true;
        }
    }
    if (any) {
        QSettings(m_path, QSettings::IniFormat).setValue("newApps", m_newApps);
        emit newAppsChanged();
    }
}

void HomeLayout::opened(const QString &id)
{
    if (m_newApps.removeAll(id) > 0) {
        QSettings(m_path, QSettings::IniFormat).setValue("newApps", m_newApps);
        emit newAppsChanged();
    }
}

void HomeLayout::setPages(const QVariantList &pages)
{
    m_pages = pages;
    m_saved = true;
    save();
    emit changed();
}

void HomeLayout::setDock(const QStringList &dock)
{
    m_dock = dock;
    m_dockSaved = true;
    save();
    emit changed();
}

void HomeLayout::setWidgets(const QStringList &widgets)
{
    m_widgets = widgets;
    save();
    emit changed();
}

void HomeLayout::save()
{
    QSettings s(m_path, QSettings::IniFormat);
    if (m_saved) {
        QStringList pages;
        for (const QVariant &page : m_pages) {
            QStringList cells = page.toStringList();
            for (QString &cell : cells) {
                if (cell.isEmpty()) {
                    cell = QStringLiteral("-");
                }
            }
            pages.append(cells.join(' '));
        }
        s.setValue("pages", pages);
    }
    if (m_dockSaved) {
        QStringList cells = m_dock;
        for (QString &cell : cells) {
            if (cell.isEmpty()) {
                cell = QStringLiteral("-");
            }
        }
        // One string, as the pages: an empty list would read back as none.
        s.setValue("dock", cells.isEmpty() ? QStringLiteral("-") : cells.join(' '));
    }
    s.setValue("widgets", m_widgets);
}
