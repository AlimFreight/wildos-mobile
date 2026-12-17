// The rows of a list of files, read off the UI thread.
//
// mode "folder": what is in path, folders first, in Files.sort order.
// mode "recent": files changed in the last 30 days in the places Recent
//                looks through, newest first, at most 30.
// mode "search": names under path that contain query, at most 200.
//
// Hidden files never show. A folder in view is watched, so files that
// appear or go while it is open show up without a refresh.
#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QTimer>

#include <atomic>
#include <memory>

struct FileEntry {
    QString path;
    QString name;
    QString kind;
    bool folder = false;
    bool thumb = false;
    qint64 size = 0;
    int count = 0;
    QDateTime modified;
};

class FileList : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QString sort READ sort WRITE setSort NOTIFY sortChanged)
    // Folders only, for picking where a move or copy goes.
    Q_PROPERTY(bool foldersOnly READ foldersOnly WRITE setFoldersOnly NOTIFY foldersOnlyChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool readable READ readable NOTIFY entriesChanged)
    Q_PROPERTY(int count READ count NOTIFY entriesChanged)
    // Every row's path, in order, for Select all.
    Q_PROPERTY(QStringList paths READ paths NOTIFY entriesChanged)
public:
    enum Role {
        PathRole = Qt::UserRole + 1,
        NameRole,
        KindRole,
        FolderRole,
        ThumbRole,
        DetailRole,
        ValueRole,
    };

    explicit FileList(QObject *parent = nullptr);
    ~FileList() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString mode() const { return m_mode; }
    void setMode(const QString &mode);
    QString path() const { return m_path; }
    void setPath(const QString &path);
    QString query() const { return m_query; }
    void setQuery(const QString &query);
    QString sort() const { return m_sort; }
    void setSort(const QString &sort);
    bool foldersOnly() const { return m_foldersOnly; }
    void setFoldersOnly(bool on);
    bool loading() const { return m_loading; }
    bool readable() const { return m_readable; }
    int count() const { return m_entries.size(); }
    QStringList paths() const;

    Q_INVOKABLE void refresh();

signals:
    void modeChanged();
    void pathChanged();
    void queryChanged();
    void sortChanged();
    void foldersOnlyChanged();
    void loadingChanged();
    void entriesChanged();

private:
    void schedule(int delay);
    void scan();
    void watch();
    void setLoading(bool on);

    QString m_mode = QStringLiteral("folder");
    QString m_path;
    QString m_query;
    QString m_sort = QStringLiteral("name");
    bool m_foldersOnly = false;
    bool m_loading = false;
    bool m_readable = true;
    QList<FileEntry> m_entries;
    QTimer m_timer;
    QFileSystemWatcher m_watcher;
    // Set when a newer scan starts, so a slow search stops early and its
    // rows are never shown.
    std::shared_ptr<std::atomic_bool> m_cancel;
    quint64 m_generation = 0;
};
