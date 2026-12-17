#include "store.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

Store::Store(QObject *parent)
    : QObject(parent)
{
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
}

QString Store::path(const QString &name) const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/" + name + ".json";
}

QVariant Store::load(const QString &name, const QVariant &fallback) const
{
    QFile f(path(name));
    if (!f.open(QIODevice::ReadOnly)) {
        return fallback;
    }
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError) {
        return fallback;
    }
    return doc.toVariant();
}

bool Store::save(const QString &name, const QVariant &value)
{
    QSaveFile f(path(name));
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    f.write(QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact));
    const bool ok = f.commit();
    if (ok) {
        emit saved(name);
    }
    return ok;
}

qint64 Store::usage(const QString &which) const
{
    const QString dir = which == "cache" ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                                         : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    qint64 total = 0;
    QDirIterator it(dir, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        total += it.nextFileInfo().size();
    }
    return total;
}

void Store::clearCache()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    for (const QFileInfo &fi : QDir(dir).entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot)) {
        // The engine's folder holds YouTube's player data; keeping it saves
        // a slow first request.
        if (fi.fileName() == "engine") {
            continue;
        }
        if (fi.isDir()) {
            QDir(fi.absoluteFilePath()).removeRecursively();
        } else {
            QFile::remove(fi.absoluteFilePath());
        }
    }
}
