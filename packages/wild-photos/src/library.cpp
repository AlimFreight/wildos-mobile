#include "library.h"

#include "exif.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrentRun>

static const QStringList kImageFilters = {"*.jpg", "*.jpeg", "*.png", "*.webp", "*.gif",
                                          "*.JPG", "*.JPEG", "*.PNG", "*.WEBP", "*.GIF"};
static const QStringList kVideoFilters = {"*.mp4", "*.webm", "*.mkv", "*.mov",
                                          "*.MP4", "*.WEBM", "*.MKV", "*.MOV"};

// A root and the folders directly inside it, each with its album name.
static QList<QPair<QString, QString>> foldersOf(const QString &root, const QString &rootAlbum)
{
    QList<QPair<QString, QString>> folders = {{root, rootAlbum}};
    for (const QFileInfo &d : QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        folders.append({d.absoluteFilePath(), d.fileName()});
    }
    return folders;
}

static QList<Photo> scanLibrary(const QString &root, const QString &videoRoot)
{
    QList<Photo> out;
    for (const bool video : {false, true}) {
        const auto folders = video ? foldersOf(videoRoot, QObject::tr("Videos"))
                                   : foldersOf(root, QObject::tr("Pictures"));
        for (const auto &[dir, album] : folders) {
            for (const QFileInfo &fi : QDir(dir).entryInfoList(video ? kVideoFilters : kImageFilters,
                                                               QDir::Files | QDir::Readable)) {
                if (fi.size() == 0) {
                    continue; // still being written
                }
                Photo p;
                p.path = fi.absoluteFilePath();
                p.album = album;
                p.video = video;
                if (video) {
                    p.taken = fi.lastModified();
                } else {
                    const Exif::Info info = Exif::read(p.path);
                    p.taken = info.taken.isValid() ? info.taken : fi.lastModified();
                    p.hasLocation = info.hasLocation;
                    p.camera = info.camera;
                }
                out.append(p);
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const Photo &a, const Photo &b) {
        return a.taken != b.taken ? a.taken > b.taken : a.path > b.path;
    });
    return out;
}

PhotoLibrary::PhotoLibrary(QObject *parent)
    : QObject(parent)
{
    m_root = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    m_videoRoot = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    // The camera saves here; making them now means the watcher sees them.
    QDir().mkpath(m_root + "/Camera");
    QDir().mkpath(m_videoRoot + "/Camera");

    m_debounce.setSingleShot(true);
    m_debounce.setInterval(400);
    connect(&m_debounce, &QTimer::timeout, this, &PhotoLibrary::rescan);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(&m_scan, &QFutureWatcher<QList<Photo>>::finished, this, [this] {
        m_photos = m_scan.result();
        m_index.clear();
        for (int i = 0; i < m_photos.size(); i++) {
            m_index.insert(m_photos[i].path, i);
        }
        m_loading = false;
        emit changed();
        emit loadingChanged();
        watch();
        if (m_again) {
            m_again = false;
            rescan();
        }
    });
    rescan();
}

void PhotoLibrary::rescan()
{
    if (m_loading) {
        m_again = true;
        return;
    }
    m_loading = true;
    emit loadingChanged();
    m_scan.setFuture(QtConcurrent::run(scanLibrary, m_root, m_videoRoot));
}

void PhotoLibrary::watch()
{
    QStringList dirs;
    for (const QString &root : {m_root, m_videoRoot}) {
        dirs.append(root);
        for (const QFileInfo &d : QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            dirs.append(d.absoluteFilePath());
        }
    }
    const QStringList watched = m_watcher.directories();
    for (const QString &d : dirs) {
        if (!watched.contains(d)) {
            m_watcher.addPath(d);
        }
    }
}

const Photo *PhotoLibrary::find(const QString &path) const
{
    const auto it = m_index.constFind(path);
    return it == m_index.cend() ? nullptr : &m_photos.at(*it);
}

QString PhotoLibrary::dayTitle(const QDate &day)
{
    const QDate today = QDate::currentDate();
    const QLocale locale;
    if (day == today) return QObject::tr("Today");
    if (day == today.addDays(-1)) return QObject::tr("Yesterday");
    if (day > today.addDays(-7) && day < today) return locale.standaloneDayName(day.dayOfWeek());
    if (day.year() == today.year()) return locale.toString(day, "dddd d MMMM");
    return locale.toString(day, "d MMMM yyyy");
}

QString PhotoLibrary::takenText(const QString &path) const
{
    const Photo *p = find(path);
    if (!p) return {};
    const QDate day = p->taken.date();
    const QDate today = QDate::currentDate();
    if (day == today) return tr("Taken today");
    if (day == today.addDays(-1)) return tr("Taken yesterday");
    const QLocale locale;
    if (day > today.addDays(-7) && day < today) return tr("Taken on %1").arg(locale.standaloneDayName(day.dayOfWeek()));
    if (day.year() == today.year()) return tr("Taken on %1").arg(locale.toString(day, "d MMMM"));
    return tr("Taken on %1").arg(locale.toString(day, "d MMMM yyyy"));
}

QString PhotoLibrary::dateText(const QString &path) const
{
    const Photo *p = find(path);
    if (!p) return {};
    return dayTitle(p->taken.date()) + " " + QLocale().toString(p->taken.time(), "HH:mm");
}

bool PhotoLibrary::hasLocation(const QString &path) const
{
    const Photo *p = find(path);
    return p && p->hasLocation;
}

QString PhotoLibrary::camera(const QString &path) const
{
    const Photo *p = find(path);
    return p ? p->camera : QString();
}

bool PhotoLibrary::isVideo(const QString &path) const
{
    const Photo *p = find(path);
    return p ? p->video : isVideoFile(path);
}

bool PhotoLibrary::isVideoFile(const QString &path)
{
    static const QStringList suffixes = {"mp4", "webm", "mkv", "mov"};
    return suffixes.contains(QFileInfo(path).suffix().toLower());
}

int PhotoLibrary::trash(const QStringList &paths)
{
    int n = 0;
    for (const QString &p : paths) {
        if (QFile::moveToTrash(p)) {
            n++;
        }
    }
    if (n) {
        rescan();
    }
    return n;
}

PhotoGrid::PhotoGrid(QObject *parent)
    : QAbstractListModel(parent)
{
}

void PhotoGrid::setLibrary(PhotoLibrary *l)
{
    if (m_library == l) return;
    if (m_library) disconnect(m_library, nullptr, this, nullptr);
    m_library = l;
    if (m_library) connect(m_library, &PhotoLibrary::changed, this, &PhotoGrid::rebuild);
    emit libraryChanged();
    rebuild();
}

void PhotoGrid::setAlbum(const QString &a)
{
    if (m_album == a) return;
    m_album = a;
    emit albumChanged();
    rebuild();
}

void PhotoGrid::setQuery(const QString &q)
{
    if (m_query == q) return;
    m_query = q;
    emit queryChanged();
    rebuild();
}

void PhotoGrid::setColumns(int c)
{
    if (m_columns == c || c < 1) return;
    m_columns = c;
    emit columnsChanged();
    rebuild();
}

bool PhotoGrid::matches(const Photo &p) const
{
    if (!m_album.isEmpty() && p.album != m_album) {
        return false;
    }
    const QString q = m_query.trimmed();
    if (q.isEmpty()) {
        return true;
    }
    const QLocale locale;
    const QDate d = p.taken.date();
    const QString haystack = QStringList({
        p.album, QFileInfo(p.path).completeBaseName(),
        locale.monthName(d.month()), locale.standaloneMonthName(d.month()),
        locale.dayName(d.dayOfWeek()), QString::number(d.year()),
        PhotoLibrary::dayTitle(d), p.camera,
    }).join(' ').toLower();
    const QStringList words = q.toLower().split(' ', Qt::SkipEmptyParts);
    return std::all_of(words.begin(), words.end(), [&](const QString &w) { return haystack.contains(w); });
}

void PhotoGrid::rebuild()
{
    beginResetModel();
    m_rows.clear();
    m_paths.clear();
    if (m_library) {
        QList<const Photo *> chosen;
        for (const Photo &p : m_library->photos()) {
            if (matches(p)) chosen.append(&p);
        }
        int i = 0;
        while (i < chosen.size()) {
            const QDate day = chosen[i]->taken.date();
            int j = i;
            while (j < chosen.size() && chosen[j]->taken.date() == day) j++;
            const int n = j - i;
            Row header;
            header.header = true;
            header.title = PhotoLibrary::dayTitle(day);
            // Today is still filling up, so it carries no count.
            if (day != QDate::currentDate()) {
                header.detail = n == 1 ? tr("1 photo") : tr("%1 photos").arg(n);
            }
            header.first = m_paths.size();
            header.day = day;
            m_rows.append(header);
            for (int k = i; k < j; k += m_columns) {
                Row row;
                row.first = m_paths.size() + (k - i);
                row.day = day;
                row.sectionStart = k == i;
                for (int c = k; c < qMin(k + m_columns, j); c++) row.paths.append(chosen[c]->path);
                m_rows.append(row);
            }
            for (int k = i; k < j; k++) m_paths.append(chosen[k]->path);
            i = j;
        }
    }
    endResetModel();
    emit photosChanged();
}

int PhotoGrid::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant PhotoGrid::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const Row &r = m_rows.at(index.row());
    switch (role) {
    case KindRole: return r.header ? QStringLiteral("header") : QStringLiteral("photos");
    case TitleRole: return r.title;
    case DetailRole: return r.detail;
    case PathsRole: return r.paths;
    case FirstRole: return r.first;
    case DayRole: return r.day;
    case SectionStartRole: return r.sectionStart;
    }
    return {};
}

QHash<int, QByteArray> PhotoGrid::roleNames() const
{
    return {{KindRole, "kind"}, {TitleRole, "title"}, {DetailRole, "detail"},
            {PathsRole, "paths"}, {FirstRole, "first"}, {DayRole, "day"},
            {SectionStartRole, "sectionStart"}};
}

int PhotoGrid::rowOf(int photoIndex) const
{
    for (int i = 0; i < m_rows.size(); i++) {
        const Row &r = m_rows.at(i);
        if (!r.header && photoIndex >= r.first && photoIndex < r.first + r.paths.size()) return i;
    }
    return -1;
}

void AlbumModel::setLibrary(PhotoLibrary *l)
{
    if (m_library == l) return;
    if (m_library) disconnect(m_library, nullptr, this, nullptr);
    m_library = l;
    if (m_library) connect(m_library, &PhotoLibrary::changed, this, &AlbumModel::rebuild);
    emit libraryChanged();
    rebuild();
}

void AlbumModel::rebuild()
{
    beginResetModel();
    m_albums.clear();
    if (m_library) {
        QHash<QString, int> at;
        for (const Photo &p : m_library->photos()) {
            auto it = at.find(p.album);
            if (it == at.end()) {
                at.insert(p.album, m_albums.size());
                m_albums.append({p.album, 1, p.path});
            } else {
                m_albums[*it].count++;
            }
        }
        // Camera first, then A to Z.
        std::sort(m_albums.begin(), m_albums.end(), [](const Album &a, const Album &b) {
            if ((a.name == "Camera") != (b.name == "Camera")) return a.name == "Camera";
            return a.name.localeAwareCompare(b.name) < 0;
        });
    }
    endResetModel();
    emit countChanged();
}

int AlbumModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_albums.size();
}

QVariant AlbumModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_albums.size()) return {};
    const Album &a = m_albums.at(index.row());
    switch (role) {
    case NameRole: return a.name;
    case CountRole: return a.count;
    case CoverRole: return a.cover;
    }
    return {};
}

QHash<int, QByteArray> AlbumModel::roleNames() const
{
    return {{NameRole, "name"}, {CountRole, "count"}, {CoverRole, "cover"}};
}
