// Installed apps and App info: what each app is, where it came from, what
// it can use and how much space it takes, plus Open, Stop and Uninstall.
// Flatpak apps report their real sandbox permissions; apps installed from
// Debian packages are not sandboxed and say so.
#pragma once

#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QVariantMap>

class AppList : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString busy READ busy NOTIFY busyChanged)
public:
    enum Roles { IdRole = Qt::UserRole + 1, NameRole, IconRole, FlatpakRole, StoreRole };

    struct App {
        QString id;
        QString name;
        QString path;
        QString exec;
        QString themeIcon;
        QString iconKey;
        QString flatpak;
        bool platform = false;
        QStringList mimeTypes;
        QStringList categories;
    };

    explicit AppList(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return m_apps.size(); }
    QString busy() const { return m_busy; }

    Q_INVOKABLE bool exists(const QString &id) const;
    Q_INVOKABLE QString icon(const QString &id) const;
    Q_INVOKABLE QString name(const QString &id) const;
    // Everything the App info page shows. Slow parts (flatpak, dpkg) run
    // here, once per page.
    Q_INVOKABLE QVariantMap info(const QString &id) const;
    Q_INVOKABLE bool running(const QString &id) const;
    Q_INVOKABLE void open(const QString &id);
    Q_INVOKABLE void stop(const QString &id);
    Q_INVOKABLE void uninstall(const QString &id);

    // Default apps (role: browser, phone, messages, camera), kept in
    // ~/.config/mimeapps.list as the freedesktop spec has it. A role's
    // candidates are the installed apps that say they handle it.
    Q_INVOKABLE QVariantList candidates(const QString &role) const;
    Q_INVOKABLE QString defaultApp(const QString &role) const;
    Q_INVOKABLE void setDefaultApp(const QString &role, const QString &id);
    Q_INVOKABLE QVariantMap describe(const QString &id) const;
    // Store apps whose manifest asks for a permission (prefix: any that
    // starts with it, as "files:"), each {id, name}, by name.
    // Every app on the phone, {id, name}, by name.
    Q_INVOKABLE QVariantList all() const;
    Q_INVOKABLE QVariantList withPermission(const QString &permission, bool prefix = false) const;

signals:
    void countChanged();
    void busyChanged();
    void uninstalled(const QString &id, bool ok, const QString &message);
    void defaultsChanged();

private slots:
    void reload();

private:
    const App *find(const QString &id) const;
    static QString iconSource(const App &app);
    QList<qint64> pidsFor(const App &app) const;
    QString packageOf(const App &app) const;

    QList<App> m_apps;
    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer;
    QString m_busy;
};
