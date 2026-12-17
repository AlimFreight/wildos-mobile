#include "gallery.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace {

QString localPath(const QUrl &u) { return u.isLocalFile() ? u.toLocalFile() : u.toString(); }

}

QStringList Gallery::importPicked(const QStringList &urls, const QStringList &names)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/outbox/"
                        + QString::number(QDateTime::currentMSecsSinceEpoch());
    QDir().mkpath(dir);
    QStringList out;
    for (qsizetype i = 0; i < urls.size(); i++) {
        QString name = QFileInfo(i < names.size() ? names.at(i) : QString()).fileName();
        if (name.isEmpty()) name = QStringLiteral("file-%1").arg(i + 1);
        QFile in(localPath(QUrl(urls.at(i))));
        QFile copy(dir + "/" + name);
        if (!in.open(QIODevice::ReadOnly) || !copy.open(QIODevice::WriteOnly)) continue;
        while (!in.atEnd()) copy.write(in.read(1 << 20));
        out << copy.fileName();
    }
    return out;
}

bool Gallery::copyTo(const QUrl &from, const QUrl &to)
{
    QFile in(localPath(from));
    QFile out(localPath(to));
    if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    while (!in.atEnd()) {
        if (out.write(in.read(1 << 20)) < 0) return false;
    }
    return true;
}

QStringList Gallery::sharedFiles(const QString &dir) const
{
    QStringList out;
    for (const QFileInfo &fi : QDir(dir).entryInfoList(QDir::Files, QDir::Name)) {
        if (fi.fileName() != u"shared.txt") out << fi.absoluteFilePath();
    }
    return out;
}

QString Gallery::sharedText(const QString &dir) const
{
    QFile f(dir + "/shared.txt");
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

