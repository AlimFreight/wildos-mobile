// What is on the home screen and where: app pages and widgets, kept in
// ~/.config/wildos/home.conf. Only the shell writes it (edit mode).
#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class HomeLayout : public QObject
{
    Q_OBJECT
    // A list of pages, each a list of grid cells in reading order: a desktop
    // id, or "" for an empty cell.
    Q_PROPERTY(QVariantList pages READ pages WRITE setPages NOTIFY changed)
    // The dock: the row of cells under the pages, the same on every page
    // (Android's hotseat). Desktop ids, "" for an empty cell.
    Q_PROPERTY(QStringList dock READ dock WRITE setDock NOTIFY changed)
    // False until the dock has been saved once; home then fills it with the
    // usual four (phone, messages, browser, camera) from what is installed.
    Q_PROPERTY(bool dockSaved READ dockSaved NOTIFY changed)
    // Widget ids in order: weather, favourites, media, timer.
    Q_PROPERTY(QStringList widgets READ widgets WRITE setWidgets NOTIFY changed)
    // False until the layout has been saved once; home then lays out the
    // design's default grid from whatever is installed.
    Q_PROPERTY(bool saved READ saved NOTIFY changed)
    // Apps installed since the shell last looked and not opened yet: their
    // icons carry a "new" dot.
    Q_PROPERTY(QStringList newApps READ newApps NOTIFY newAppsChanged)
public:
    explicit HomeLayout(QObject *parent = nullptr);

    QVariantList pages() const { return m_pages; }
    QStringList widgets() const { return m_widgets; }
    QStringList dock() const { return m_dock; }
    bool dockSaved() const { return m_dockSaved; }
    void setDock(const QStringList &dock);
    bool saved() const { return m_saved; }

    void setPages(const QVariantList &pages);
    void setWidgets(const QStringList &widgets);
    QStringList newApps() const { return m_newApps; }

    // Compares the installed apps with the ones seen before (home.conf
    // knownApps) and returns {added, removed}. The first time there is no
    // record, everything counts as already known.
    Q_INVOKABLE QVariantMap appsChanged(const QStringList &installed);
    Q_INVOKABLE void markNew(const QStringList &ids);
    // The app was opened: no more dot.
    Q_INVOKABLE void opened(const QString &id);

signals:
    void changed();
    void newAppsChanged();

private:
    void save();

    QString m_path;
    QVariantList m_pages;
    QStringList m_widgets;
    QStringList m_dock;
    bool m_dockSaved = false;
    QStringList m_newApps;
    bool m_saved = false;
};
