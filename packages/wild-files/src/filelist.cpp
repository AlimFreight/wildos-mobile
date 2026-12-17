#include "filelist.h"

#include "files.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QSet>
#include <QtConcurrent>

#include <algorithm>

namespace {

constexpr int kRecentDays = 30;
constexpr int kRecentMax = 30;
constexpr int kSearchMax = 200;
// Enough for a phone's worth of folders; a search never stalls on a
// folder of a million files.
constexpr int kMaxVisits = 60000;

struct Job {
    QString mode;
    QString path;
    QString query;
    QString sort;
    bool foldersOnly = false;
    QStringList roots;
};

struct Scan {
    QList<FileEntry> entries;
    bool readable = true;
};

FileEntry entryFor(const QFileInfo &fi)
{
    FileEntry e;
    e.path = fi.absoluteFilePath();
    e.name = fi.fileName();
    e.folder = fi.isDir();
    e.kind = Files::kindOf(fi);
    e.thumb = !e.folder && Files::hasThumbnail(fi);
    e.size = e.folder ? 0 : fi.size();
    e.modified = fi.lastModified();
    if (e.folder) {
        e.count = QDir(e.path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size();
    }
    return e;
}

void sortEntries(QList<FileEntry> &list, const QString &sort)
{
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(list.begin(), list.end(), [&](const FileEntry &a, const FileEntry &b) {
        if (a.folder != b.folder) return a.folder;
        if (sort == "date" && a.modified != b.modified) return a.modified > b.modified;
        if (sort == "size") {
            const qint64 sa = a.folder ? a.count : a.size;
            const qint64 sb = b.folder ? b.count : b.size;
            if (sa != sb) return sa > sb;
        }
        return collator.compare(a.name, b.name) < 0;
    });
}

// Every folder below roots, breadth first, without going into hidden
// folders or following links. visit returns false to stop.
template<typename Visit>
void walk(const QStringList &roots, const std::atomic_bool &cancel, Visit &&visit)
{
    QStringList queue = roots;
    QSet<QString> seenDirs;
    int visits = 0;
    while (!queue.isEmpty() && !cancel) {
        const QString dir = QDir::cleanPath(queue.takeFirst());
        // The places can sit inside one another.
        if (seenDirs.contains(dir)) continue;
        seenDirs.insert(dir);
        const auto entries = QDir(dir).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot);
        for (const QFileInfo &fi : entries) {
            if (++visits > kMaxVisits || cancel) return;
            if (fi.isDir() && !fi.isSymLink()) queue.append(fi.absoluteFilePath());
            if (!visit(fi)) return;
        }
    }
}

Scan runScan(const Job &job, const std::atomic_bool &cancel)
{
    Scan out;
    if (job.mode == "recent") {
        const QDateTime since = QDateTime::currentDateTime().addDays(-kRecentDays);
        QList<QFileInfo> found;
        walk(job.roots, cancel, [&](const QFileInfo &fi) {
            if (!fi.isDir() && fi.lastModified() >= since) found.append(fi);
            return true;
        });
        std::sort(found.begin(), found.end(), [](const QFileInfo &a, const QFileInfo &b) {
            return a.lastModified() > b.lastModified();
        });
        for (int i = 0; i < found.size() && i < kRecentMax; i++) {
            out.entries.append(entryFor(found.at(i)));
        }
        return out;
    }
    if (job.mode == "search") {
        const QString q = job.query.trimmed();
        if (q.isEmpty()) return out;
        walk({job.path}, cancel, [&](const QFileInfo &fi) {
            if (fi.fileName().contains(q, Qt::CaseInsensitive)) out.entries.append(entryFor(fi));
            return out.entries.size() < kSearchMax;
        });
        sortEntries(out.entries, "name");
        return out;
    }
    const QFileInfo dir(job.path);
    out.readable = dir.isDir() && dir.isReadable();
    QDir::Filters filters = QDir::NoDotAndDotDot | (job.foldersOnly ? QDir::Dirs : QDir::AllEntries);
    const auto entries = QDir(job.path).entryInfoList(filters);
    for (const QFileInfo &fi : entries) {
        if (cancel) return out;
        out.entries.append(entryFor(fi));
    }
    sortEntries(out.entries, job.sort);
    return out;
}

QString itemsText(int n)
{
    return n == 0 ? QObject::tr("Empty") : n == 1 ? QObject::tr("1 item") : QObject::tr("%1 items").arg(n);
}

}

FileList::FileList(QObject *parent)
    : QAbstractListModel(parent)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &FileList::scan);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { schedule(300); });
    if (Files *files = Files::instance()) {
        connect(files, &Files::changed, this, [this] { schedule(0); });
    }
    schedule(0);
}

FileList::~FileList()
{
    if (m_cancel) *m_cancel = true;
}

int FileList::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_entries.size();
}

QVariant FileList::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size()) return {};
    const FileEntry &e = m_entries.at(index.row());
    switch (role) {
    case PathRole: return e.path;
    case NameRole: return e.name;
    case KindRole: return e.kind;
    case FolderRole: return e.folder;
    case ThumbRole: return e.thumb;
    case DetailRole: {
        const QString when = Files::dateText(e.modified);
        if (m_mode == "folder") return when;
        // Recent and search mix folders, so say where each one is.
        const QString where = Files::instance() ? Files::instance()->displayName(QFileInfo(e.path).absolutePath())
                                                : QFileInfo(e.path).absolutePath();
        return tr("%1 in %2").arg(when, where);
    }
    case ValueRole: return e.folder ? itemsText(e.count) : Files::formatSize(double(e.size));
    }
    return {};
}

QHash<int, QByteArray> FileList::roleNames() const
{
    return {
        {PathRole, "path"},
        {NameRole, "name"},
        {KindRole, "kind"},
        {FolderRole, "folder"},
        {ThumbRole, "thumb"},
        {DetailRole, "detail"},
        {ValueRole, "value"},
    };
}

void FileList::setMode(const QString &mode)
{
    if (mode == m_mode) return;
    m_mode = mode;
    emit modeChanged();
    schedule(0);
}

void FileList::setPath(const QString &path)
{
    const QString clean = path.isEmpty() ? QString() : QDir::cleanPath(path);
    if (clean == m_path) return;
    m_path = clean;
    emit pathChanged();
    schedule(0);
}

void FileList::setQuery(const QString &query)
{
    if (query == m_query) return;
    m_query = query;
    emit queryChanged();
    // Typing: wait for a pause before walking the whole phone again.
    m_timer.start(250);
}

void FileList::setSort(const QString &sort)
{
    if (sort == m_sort) return;
    m_sort = sort;
    emit sortChanged();
    schedule(0);
}

void FileList::setFoldersOnly(bool on)
{
    if (on == m_foldersOnly) return;
    m_foldersOnly = on;
    emit foldersOnlyChanged();
    schedule(0);
}

QStringList FileList::paths() const
{
    QStringList out;
    out.reserve(m_entries.size());
    for (const FileEntry &e : m_entries) out.append(e.path);
    return out;
}

void FileList::refresh()
{
    schedule(0);
}

void FileList::schedule(int delay)
{
    // The first property set wins the delay unless a shorter one follows.
    if (m_timer.isActive() && m_timer.remainingTime() <= delay) return;
    m_timer.start(delay);
}

void FileList::setLoading(bool on)
{
    if (on == m_loading) return;
    m_loading = on;
    emit loadingChanged();
}

void FileList::watch()
{
    if (!m_watcher.directories().isEmpty()) m_watcher.removePaths(m_watcher.directories());
    QStringList dirs;
    if (m_mode == "folder" && !m_path.isEmpty()) {
        dirs << m_path;
    } else if (m_mode == "recent" && Files::instance()) {
        dirs = Files::instance()->recentRoots();
    }
    for (const QString &d : std::as_const(dirs)) {
        if (QFileInfo(d).isDir()) m_watcher.addPath(d);
    }
}

void FileList::scan()
{
    if (m_cancel) *m_cancel = true;
    if (m_mode != "recent" && m_path.isEmpty()) return;
    if (m_mode == "search" && m_query.trimmed().isEmpty()) {
        beginResetModel();
        m_entries.clear();
        endResetModel();
        setLoading(false);
        emit entriesChanged();
        return;
    }

    Job job;
    job.mode = m_mode;
    job.path = m_path;
    job.query = m_query;
    job.sort = m_sort;
    job.foldersOnly = m_foldersOnly;
    if (m_mode == "recent" && Files::instance()) job.roots = Files::instance()->recentRoots();
    watch();

    auto cancel = std::make_shared<std::atomic_bool>(false);
    m_cancel = cancel;
    const quint64 generation = ++m_generation;
    setLoading(true);

    auto *watcher = new QFutureWatcher<Scan>(this);
    connect(watcher, &QFutureWatcher<Scan>::finished, this, [this, watcher, generation] {
        const Scan result = watcher->result();
        watcher->deleteLater();
        if (generation != m_generation) return;
        setLoading(false);
        bool same = result.entries.size() == m_entries.size();
        for (int i = 0; same && i < m_entries.size(); i++) {
            same = m_entries.at(i).path == result.entries.at(i).path;
        }
        // The same rows in the same order keep the list where it was
        // scrolled to; only what they say changes.
        if (same) {
            m_entries = result.entries;
            if (!m_entries.isEmpty()) emit dataChanged(index(0), index(m_entries.size() - 1));
        } else {
            beginResetModel();
            m_entries = result.entries;
            endResetModel();
        }
        m_readable = result.readable;
        emit entriesChanged();
    });
    watcher->setFuture(QtConcurrent::run([job, cancel] { return runScan(job, *cancel); }));
}
