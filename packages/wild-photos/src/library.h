// The photos and videos on the phone: everything in ~/Pictures and ~/Videos
// and the folders directly inside them (Camera, Screenshots, Screen
// recordings and any the user makes). Each folder is an album, so the
// camera's photos and videos share one. Photos are dated from EXIF, or from
// the file when EXIF has no date; videos from the file.
#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QTimer>

struct Photo {
    QString path;
    QString album;
    QDateTime taken;
    bool hasLocation = false;
    QString camera;
    bool video = false;
};

class PhotoLibrary : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString root READ root CONSTANT)
public:
    explicit PhotoLibrary(QObject *parent = nullptr);

    const QList<Photo> &photos() const { return m_photos; }
    int count() const { return m_photos.size(); }
    bool loading() const { return m_loading; }
    QString root() const { return m_root; }

    // For the viewer and the share sheet.
    Q_INVOKABLE QString takenText(const QString &path) const;   // "Taken today"
    Q_INVOKABLE QString dateText(const QString &path) const;    // "Today 09:41"
    Q_INVOKABLE bool hasLocation(const QString &path) const;
    Q_INVOKABLE QString camera(const QString &path) const;
    Q_INVOKABLE bool isVideo(const QString &path) const;
    // Moves photos to the trash. Returns how many went.
    Q_INVOKABLE int trash(const QStringList &paths);
    Q_INVOKABLE void rescan();

    // "Today", "Yesterday", a weekday within the last week, else a date.
    static QString dayTitle(const QDate &day);
    // By the name alone, for the thumbnailer, which has no library.
    static bool isVideoFile(const QString &path);

signals:
    void changed();
    void loadingChanged();

private:
    void watch();
    const Photo *find(const QString &path) const;

    QString m_root;
    QString m_videoRoot;
    QList<Photo> m_photos;
    QHash<QString, int> m_index;
    bool m_loading = false;
    bool m_again = false;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QFutureWatcher<QList<Photo>> m_scan;
};

// Rows for a photo grid: a day heading, then rows of three photos. Filters
// by album or by a search. Rows rather than cells, so a ListView can create
// only what is on screen.
class PhotoGrid : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(PhotoLibrary *library READ library WRITE setLibrary NOTIFY libraryChanged)
    Q_PROPERTY(QString album READ album WRITE setAlbum NOTIFY albumChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(int columns READ columns WRITE setColumns NOTIFY columnsChanged)
    Q_PROPERTY(QStringList photos READ photos NOTIFY photosChanged)
public:
    enum Roles { KindRole = Qt::UserRole + 1, TitleRole, DetailRole, PathsRole, FirstRole, DayRole, SectionStartRole };

    explicit PhotoGrid(QObject *parent = nullptr);

    PhotoLibrary *library() const { return m_library; }
    void setLibrary(PhotoLibrary *l);
    QString album() const { return m_album; }
    void setAlbum(const QString &a);
    QString query() const { return m_query; }
    void setQuery(const QString &q);
    int columns() const { return m_columns; }
    void setColumns(int c);
    QStringList photos() const { return m_paths; }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Row that shows the photo at index in photos, for scrolling to it.
    Q_INVOKABLE int rowOf(int photoIndex) const;

signals:
    void libraryChanged();
    void albumChanged();
    void queryChanged();
    void columnsChanged();
    void photosChanged();

private:
    void rebuild();
    bool matches(const Photo &p) const;

    struct Row {
        bool header = false;
        QString title;
        QString detail;
        QStringList paths;
        int first = 0;
        QDate day;
        bool sectionStart = false;
    };
    PhotoLibrary *m_library = nullptr;
    QString m_album;
    QString m_query;
    int m_columns = 3;
    QList<Row> m_rows;
    QStringList m_paths;
};

// Albums: one per folder, newest photo first as the cover.
class AlbumModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(PhotoLibrary *library READ library WRITE setLibrary NOTIFY libraryChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
public:
    enum Roles { NameRole = Qt::UserRole + 1, CountRole, CoverRole };

    explicit AlbumModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}

    PhotoLibrary *library() const { return m_library; }
    void setLibrary(PhotoLibrary *l);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void libraryChanged();
    void countChanged();

private:
    void rebuild();

    struct Album { QString name; int count = 0; QString cover; };
    PhotoLibrary *m_library = nullptr;
    QList<Album> m_albums;
};
