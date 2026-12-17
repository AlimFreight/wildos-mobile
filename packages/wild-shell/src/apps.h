// Installed apps, from .desktop files, sorted A to Z.
#pragma once

#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QSet>
#include <QTimer>

struct App {
    QString id;        // desktop file id without ".desktop"
    QString name;
    QString iconKey;   // one of our pebble icons, or empty
    QString themeIcon; // icon name from the desktop file
    QString path;
    QString appId;     // what the app's window reports (StartupWMClass or id)
    QString exec;      // the Exec line
    QString workDir;   // Path, where the app wants to start
    bool platform = false; // a Wild OS platform app (X-WildOS-App), which wild-apps can remove
    bool ownScope = false; // its launcher makes its own scope (a sideloaded Flatpak)
    QStringList actions; // desktop actions, in the file's order
    bool portraitOnly = false; // X-WildOS-Orientation=portrait, as Android's screenOrientation
    bool alwaysDark = false; // X-WildOS-Appearance=dark: dark in either theme (a viewfinder, a video player)
};

class AppModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Roles { IdRole = Qt::UserRole + 1, NameRole, IconRole, AppIdRole, IconKeyRole };

    explicit AppModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return m_apps.size(); }

    // Look-ups for QML: icon source and name for a desktop id or window app id.
    Q_INVOKABLE QString icon(const QString &idOrAppId) const;
    Q_INVOKABLE QString name(const QString &idOrAppId) const;
    Q_INVOKABLE QString appIdFor(const QString &id) const;
    // The desktop id for a desktop id or a window's app id.
    Q_INVOKABLE QString desktopId(const QString &idOrAppId) const;
    // The desktop id of the app a window belongs to (its Wayland app id),
    // without the upstream-to-Wild OS replacement: what wildos-perfd calls it.
    QString desktopIdForWindow(const QString &appId) const;
    Q_INVOKABLE bool installed(const QString &id) const;
    // Whether the app may be turned to landscape. A window with no desktop
    // file is let turn, as most apps are drawn for any shape.
    Q_INVOKABLE bool rotates(const QString &idOrAppId) const;
    // Whether the app draws itself dark whatever the theme, so the status
    // bar over it stays white in the light theme.
    Q_INVOKABLE bool alwaysDark(const QString &idOrAppId) const;
    // Android apps (Waydroid): whether they are installed, and stopping
    // Android once none is open (docs/android-apps.md).
    Q_INVOKABLE bool androidAvailable() const;
    Q_INVOKABLE void stopAndroid();
    // Pauses or resumes the whole Android container (Waydroid's freezer).
    Q_INVOKABLE void freezeAndroid(bool frozen);
    static bool androidUnit();
    Q_INVOKABLE void launch(const QString &id);
    // Our pebble icon key for an app ("phone", "messages"), or empty.
    Q_INVOKABLE QString iconKey(const QString &idOrAppId) const;
    // Every app id, A to Z.
    Q_INVOKABLE QStringList ids() const;
    // The app's desktop actions as [{id, name}], for the long-press menu.
    Q_INVOKABLE QVariantList actions(const QString &id) const;
    Q_INVOKABLE void launchAction(const QString &id, const QString &action);
    // Only platform apps (installed by wild-apps) can be removed by the user;
    // the rest are the system's.
    Q_INVOKABLE bool removable(const QString &id) const;
    Q_INVOKABLE void uninstall(const QString &id);
    // Settings > Apps > this app (wild-settings --app-info).
    Q_INVOKABLE void openAppInfo(const QString &id);
    // Ends an app that did not close when asked (its scopes are stopped).
    Q_INVOKABLE void forceStop(const QString &idOrAppId);
    // A page of the Settings app (wild-settings --page NAME), such as
    // "style-home" for Customise in edit mode.
    Q_INVOKABLE void openSettingsPage(const QString &page);

signals:
    void countChanged();
    void launched(const QString &id);
    void uninstallFinished(const QString &id, bool ok);

private:
    void openSettings(const QStringList &args);
    void reload();
    const App *find(const QString &idOrAppId) const;
    QString iconSource(const App &app) const;
    // Bumped on every reload, so an icon that changed under the same name
    // (an update from the Store) is fetched again rather than taken from
    // Qt Quick's image cache.
    int m_iconGeneration = 0;
    static bool launchApp(const App &app, const QString &exec);

    QList<App> m_apps;
    // Hidden entries that ask for a dark look (setup has no launcher icon).
    QSet<QString> m_darkHidden;
    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer;
};
