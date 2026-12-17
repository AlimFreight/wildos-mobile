// Everything Files does to the phone's files: the places on Home, how full
// the phone is, opening a file in its app, and the operations on a
// selection. The operations run off the UI thread, one after another, and
// report back with a line for the toast.
#pragma once

#include <QDateTime>
#include <QFileInfo>
#include <QObject>
#include <QSettings>
#include <QVariantList>

#include <functional>

class Files : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString home READ home CONSTANT)
    // [{ key, title, path, count }]: Downloads, Pictures, Videos, Documents,
    // Music and the whole home folder.
    Q_PROPERTY(QVariantList places READ places NOTIFY placesChanged)
    Q_PROPERTY(double storageTotal READ storageTotal NOTIFY storageChanged)
    Q_PROPERTY(double storageFree READ storageFree NOTIFY storageChanged)
    // "name", "date" or "size", kept between runs.
    Q_PROPERTY(QString sort READ sort WRITE setSort NOTIFY sortChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
public:
    explicit Files(QObject *parent = nullptr);
    static Files *instance();

    QString home() const;
    QVariantList places() const { return m_places; }
    double storageTotal() const { return m_storageTotal; }
    double storageFree() const { return m_storageFree; }
    QString sort() const;
    void setSort(const QString &sort);
    bool busy() const { return m_running > 0; }

    // The folders Recent looks through.
    QStringList recentRoots() const;

    // Re-reads the places' counts and the free space.
    Q_INVOKABLE void refresh();
    // In its default app; pictures and videos in Photos.
    Q_INVOKABLE void open(const QString &path);

    // "Phone storage" for the home folder, else the folder's own name.
    Q_INVOKABLE QString displayName(const QString &path) const;
    Q_INVOKABLE QString parentOf(const QString &path) const;
    Q_INVOKABLE QString sizeText(double bytes) const;
    // Empty when name can be used for a new item in dir. current is the
    // item being renamed, which may keep its own name.
    Q_INVOKABLE QString nameError(const QString &dir, const QString &name, const QString &current = {}) const;

    Q_INVOKABLE void trash(const QStringList &paths);
    Q_INVOKABLE void rename(const QString &path, const QString &name);
    Q_INVOKABLE void copy(const QStringList &paths, const QString &dir);
    Q_INVOKABLE void move(const QStringList &paths, const QString &dir);
    Q_INVOKABLE void makeFolder(const QString &dir, const QString &name);

    // "folder", "image", "video", "audio", "document", "archive" or "file".
    static QString kindOf(const QFileInfo &info);
    // Whether the thumbnailer can read it.
    static bool hasThumbnail(const QFileInfo &info);
    // "Today 09:41", "Yesterday", "12 Mar", "12 Mar 2025".
    static QString dateText(const QDateTime &when);
    static QString formatSize(double bytes);

signals:
    void placesChanged();
    void storageChanged();
    void sortChanged();
    void busyChanged();
    // Something on disk changed; lists re-read their folders.
    void changed();
    // A line for the toast. Empty when there is nothing to say.
    void finished(const QString &message, bool ok);

private:
    struct Result {
        QString message;
        bool ok = true;
    };
    void run(std::function<Result()> job);

    QVariantList m_places;
    double m_storageTotal = 0;
    double m_storageFree = 0;
    int m_running = 0;
    QSettings m_settings;
};
