#include "files.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFutureWatcher>
#include <QLocale>
#include <QMimeDatabase>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QThreadPool>
#include <QUrl>
#include <QtConcurrent>

namespace {

Files *g_instance = nullptr;

const QString kPhotos = QStringLiteral("org.wildos.Photos");

// What Photos itself lists and plays (its desktop file and library).
const QStringList kPhotosSuffixes = {"jpg", "jpeg", "png", "webp", "gif", "mp4", "webm", "mkv", "mov"};
const QStringList kThumbSuffixes = {"jpg", "jpeg", "png", "webp", "gif", "bmp"};
const QStringList kArchiveSuffixes = {"zip", "tar", "gz", "tgz", "xz", "bz2", "7z", "rar", "zst", "deb", "apk"};

// One at a time, so a move never races the copy queued before it.
QThreadPool *operationPool()
{
    static QThreadPool *pool = [] {
        auto *p = new QThreadPool;
        p->setMaxThreadCount(1);
        return p;
    }();
    return pool;
}

bool taken(const QString &path)
{
    return QFileInfo::exists(path) || QFileInfo(path).isSymLink();
}

// "Holiday (2).jpg" when Holiday.jpg is taken. A folder keeps its whole
// name, so "Trip 2.0" becomes "Trip 2.0 (2)".
QString uniquePath(const QString &dir, const QString &name, bool folder)
{
    QString candidate = dir + "/" + name;
    if (!taken(candidate)) {
        return candidate;
    }
    const QFileInfo fi(candidate);
    const QString base = folder ? name : fi.completeBaseName();
    const QString suffix = folder ? QString() : fi.suffix();
    for (int n = 2;; n++) {
        candidate = dir + "/" + base + QString(" (%1)").arg(n) + (suffix.isEmpty() ? QString() : "." + suffix);
        if (!taken(candidate)) {
            return candidate;
        }
    }
}

bool copyTree(const QString &src, const QString &dst)
{
    const QFileInfo fi(src);
    if (fi.isSymLink()) {
        return QFile::link(fi.symLinkTarget(), dst);
    }
    if (fi.isDir()) {
        if (!QDir().mkpath(dst)) {
            return false;
        }
        // Hidden files too: a copy is the whole folder.
        const auto entries = QDir(src).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo &e : entries) {
            if (!copyTree(e.absoluteFilePath(), dst + "/" + e.fileName())) {
                return false;
            }
        }
        return true;
    }
    return QFile::copy(src, dst);
}

bool removeTree(const QString &path)
{
    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink()) {
        return QDir(path).removeRecursively();
    }
    return QFile::remove(path);
}

// Whether folder is path itself or somewhere below it.
bool inside(const QString &path, const QString &folder)
{
    const QString p = QDir::cleanPath(path);
    const QString f = QDir::cleanPath(folder);
    return f == p || f.startsWith(p + "/");
}

QString itemsText(int n)
{
    return n == 1 ? QObject::tr("1 item") : QObject::tr("%1 items").arg(n);
}

}

Files::Files(QObject *parent)
    : QObject(parent)
    , m_settings("wildos", "files")
{
    g_instance = this;
    refresh();
}

Files *Files::instance()
{
    return g_instance;
}

QString Files::home() const
{
    return QDir::homePath();
}

QString Files::sort() const
{
    const QString s = m_settings.value("sort", "name").toString();
    return s == "date" || s == "size" ? s : QStringLiteral("name");
}

void Files::setSort(const QString &sort)
{
    if (sort == this->sort()) return;
    m_settings.setValue("sort", sort);
    m_settings.sync();
    emit sortChanged();
}

QStringList Files::recentRoots() const
{
    return {
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
        QStandardPaths::writableLocation(QStandardPaths::MoviesLocation),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
        QStandardPaths::writableLocation(QStandardPaths::MusicLocation),
    };
}

void Files::refresh()
{
    struct Place {
        QString key;
        QString title;
        QString path;
    };
    const QList<Place> list = {
        {"downloads", tr("Downloads"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)},
        {"pictures", tr("Pictures"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)},
        {"videos", tr("Videos"), QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)},
        {"documents", tr("Documents"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)},
        {"music", tr("Music"), QStandardPaths::writableLocation(QStandardPaths::MusicLocation)},
        {"phone", tr("Phone storage"), home()},
    };
    const QString homePath = home();
    auto *watcher = new QFutureWatcher<QVariantList>(this);
    connect(watcher, &QFutureWatcher<QVariantList>::finished, this, [this, watcher, homePath] {
        m_places = watcher->result();
        watcher->deleteLater();
        emit placesChanged();
        const QStorageInfo storage(homePath);
        m_storageTotal = double(storage.bytesTotal());
        m_storageFree = double(storage.bytesAvailable());
        emit storageChanged();
    });
    watcher->setFuture(QtConcurrent::run([list] {
        QVariantList out;
        for (const Place &p : list) {
            const int count = QDir(p.path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size();
            out.append(QVariantMap{{"key", p.key}, {"title", p.title}, {"path", p.path}, {"count", count}});
        }
        return out;
    }));
}

void Files::open(const QString &path)
{
    const QFileInfo fi(path);
    if (kPhotosSuffixes.contains(fi.suffix().toLower())) {
        // As the shell's screenshot preview does: the running Photos over
        // D-Bus, or a fresh one through its desktop file.
        auto bus = QDBusConnection::sessionBus();
        if (bus.interface() && bus.interface()->isServiceRegistered(kPhotos)) {
            auto msg = QDBusMessage::createMethodCall(kPhotos, "/org/wildos/Photos", kPhotos, "Show");
            msg << fi.absoluteFilePath();
            bus.call(msg, QDBus::NoBlock);
            return;
        }
        const QString desktop = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, kPhotos + ".desktop");
        if (!desktop.isEmpty() && QProcess::startDetached("gio", {"launch", desktop, fi.absoluteFilePath()})) {
            return;
        }
    }
    // gio picks the default app from the desktop files, as the shell does;
    // QDesktopServices needed xdg-open, which the phone does not have.
    auto *gio = new QProcess(this);
    const QString name = fi.fileName();
    connect(gio, &QProcess::finished, this, [this, gio, name](int code, QProcess::ExitStatus status) {
        gio->deleteLater();
        if (status != QProcess::NormalExit || code != 0) {
            emit finished(tr("No app on this phone opens %1").arg(name), false);
        }
    });
    connect(gio, &QProcess::errorOccurred, this, [this, gio, name](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            gio->deleteLater();
            emit finished(tr("No app on this phone opens %1").arg(name), false);
        }
    });
    gio->start(QStringLiteral("gio"), {QStringLiteral("open"), fi.absoluteFilePath()});
}

QString Files::displayName(const QString &path) const
{
    const QString p = QDir::cleanPath(path);
    if (p == QDir::cleanPath(home())) {
        return tr("Phone storage");
    }
    return QFileInfo(p).fileName();
}

QString Files::parentOf(const QString &path) const
{
    return QFileInfo(QDir::cleanPath(path)).absolutePath();
}

QString Files::sizeText(double bytes) const
{
    return formatSize(bytes);
}

QString Files::nameError(const QString &dir, const QString &name, const QString &current) const
{
    const QString n = name.trimmed();
    if (n.isEmpty()) {
        return tr("Type a name");
    }
    if (n.contains('/')) {
        return tr("A name cannot have / in it");
    }
    if (n == "." || n == "..") {
        return tr("That name cannot be used");
    }
    const QString target = QDir::cleanPath(dir + "/" + n);
    if (target != QDir::cleanPath(current) && taken(target)) {
        return tr("%1 is already here").arg(n);
    }
    return {};
}

void Files::run(std::function<Result()> job)
{
    m_running++;
    emit busyChanged();
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher] {
        const Result r = watcher->result();
        watcher->deleteLater();
        m_running--;
        emit busyChanged();
        emit changed();
        refresh();
        if (!r.message.isEmpty()) {
            emit finished(r.message, r.ok);
        }
    });
    watcher->setFuture(QtConcurrent::run(operationPool(), std::move(job)));
}

void Files::trash(const QStringList &paths)
{
    run([paths] {
        int moved = 0;
        for (const QString &p : paths) {
            if (QFile::moveToTrash(p)) {
                moved++;
            }
        }
        if (moved == paths.size()) {
            return Result{tr("%1 moved to the trash").arg(itemsText(moved)), true};
        }
        return Result{moved == 0 ? tr("Could not delete") : tr("Some items could not be deleted"), false};
    });
}

void Files::rename(const QString &path, const QString &name)
{
    const QString dir = parentOf(path);
    const QString error = nameError(dir, name, path);
    if (!error.isEmpty()) {
        emit finished(error, false);
        return;
    }
    const QString target = dir + "/" + name.trimmed();
    if (QDir::cleanPath(target) == QDir::cleanPath(path)) {
        return;
    }
    run([path, target] {
        if (QDir().rename(path, target)) {
            return Result{};
        }
        return Result{tr("Could not rename %1").arg(QFileInfo(path).fileName()), false};
    });
}

void Files::copy(const QStringList &paths, const QString &dir)
{
    const QString where = displayName(dir);
    run([paths, dir, where] {
        int done = 0;
        for (const QString &p : paths) {
            const QFileInfo fi(p);
            if (fi.isDir() && inside(p, dir)) {
                return Result{tr("A folder cannot go inside itself"), false};
            }
            const QString target = uniquePath(dir, fi.fileName(), fi.isDir());
            if (!copyTree(p, target)) {
                // Half a copy is worse than none.
                removeTree(target);
                return Result{tr("Could not copy %1").arg(fi.fileName()), false};
            }
            done++;
        }
        return Result{tr("%1 copied to %2").arg(itemsText(done), where), true};
    });
}

void Files::move(const QStringList &paths, const QString &dir)
{
    const QString where = displayName(dir);
    run([paths, dir, where] {
        int done = 0;
        for (const QString &p : paths) {
            const QFileInfo fi(p);
            if (fi.absolutePath() == QDir::cleanPath(dir)) {
                done++;
                continue;
            }
            if (fi.isDir() && inside(p, dir)) {
                return Result{tr("A folder cannot go inside itself"), false};
            }
            const QString target = uniquePath(dir, fi.fileName(), fi.isDir());
            if (!QDir().rename(p, target)) {
                // Another disk, such as a memory card: copy, then remove the
                // original once the copy is whole.
                if (!copyTree(p, target)) {
                    removeTree(target);
                    return Result{tr("Could not move %1").arg(fi.fileName()), false};
                }
                removeTree(p);
            }
            done++;
        }
        return Result{tr("%1 moved to %2").arg(itemsText(done), where), true};
    });
}

void Files::makeFolder(const QString &dir, const QString &name)
{
    const QString error = nameError(dir, name);
    if (!error.isEmpty()) {
        emit finished(error, false);
        return;
    }
    const QString target = dir + "/" + name.trimmed();
    run([target] {
        if (QDir().mkdir(target)) {
            return Result{};
        }
        return Result{tr("Could not make the folder"), false};
    });
}

QString Files::kindOf(const QFileInfo &info)
{
    if (info.isDir()) {
        return QStringLiteral("folder");
    }
    const QString suffix = info.suffix().toLower();
    if (kArchiveSuffixes.contains(suffix)) {
        return QStringLiteral("archive");
    }
    // By the name only: reading every file's first bytes would make a big
    // folder slow to open.
    static const QMimeDatabase db;
    const QString name = db.mimeTypeForFile(info, QMimeDatabase::MatchExtension).name();
    if (name.startsWith("image/")) return QStringLiteral("image");
    if (name.startsWith("video/")) return QStringLiteral("video");
    if (name.startsWith("audio/")) return QStringLiteral("audio");
    if (name.startsWith("text/") || name == "application/pdf" || name == "application/epub+zip"
        || name.startsWith("application/vnd.oasis.opendocument") || name.startsWith("application/vnd.openxmlformats")
        || name == "application/msword" || name == "application/rtf" || name == "application/json") {
        return QStringLiteral("document");
    }
    return QStringLiteral("file");
}

bool Files::hasThumbnail(const QFileInfo &info)
{
    return kThumbSuffixes.contains(info.suffix().toLower());
}

QString Files::dateText(const QDateTime &when)
{
    const QDate day = when.date();
    const QDate today = QDate::currentDate();
    const QLocale locale;
    if (day == today) {
        return tr("Today %1").arg(locale.toString(when.time(), "HH:mm"));
    }
    if (day == today.addDays(-1)) {
        return tr("Yesterday");
    }
    if (day.year() == today.year()) {
        return locale.toString(day, "d MMM");
    }
    return locale.toString(day, "d MMM yyyy");
}

QString Files::formatSize(double bytes)
{
    // As Settings' Storage page counts: powers of 1000.
    if (bytes < 1000) {
        return tr("%1 bytes").arg(qint64(bytes));
    }
    const char *units[] = {"KB", "MB", "GB", "TB"};
    int u = -1;
    while (bytes >= 1000 && u < 3) {
        bytes /= 1000;
        ++u;
    }
    return QStringLiteral("%1 %2").arg(QString::number(bytes, 'f', bytes < 10 ? 1 : 0), units[u]);
}
