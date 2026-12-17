#include "modules.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QSettings>
#include <QStandardPaths>

namespace {
const QStringList PHOTO_TYPES = {"*.jpg", "*.jpeg", "*.png", "*.webp", "*.heic"};
// The most kept per computer, so the list of what went stays small.
const int MaxRemembered = 2000;
} // namespace

Photos::Photos(Agent *agent)
    : Module(agent)
{
    const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    // The Camera's and the shell's screenshot folders.
    m_folders = {pictures + "/Camera", pictures + "/Screenshots"};
    auto *watcher = new QFileSystemWatcher(this);
    for (const QString &f : std::as_const(m_folders)) {
        QDir().mkpath(f);
        watcher->addPath(f);
    }
    // A photo is written in steps; wait for the folder to settle.
    m_settle.setSingleShot(true);
    m_settle.setInterval(3000);
    connect(&m_settle, &QTimer::timeout, this, &Photos::sendNew);
    connect(watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_settle.start(); });
}

void Photos::connected()
{
    m_settle.start();
}

void Photos::sendNew()
{
    if (!agent()->featureOn(feature())) {
        return;
    }
    QSettings state(QStringLiteral("wildos"), QStringLiteral("link-photos"));
    const QString key = agent()->device();
    // Only what is taken from the first connection on: pairing never sends
    // the whole camera roll.
    qint64 since = state.value(key + "/since").toLongLong();
    if (since == 0) {
        since = QDateTime::currentMSecsSinceEpoch();
        state.setValue(key + "/since", since);
    }
    QStringList sent = state.value(key + "/sent").toStringList();
    bool changed = false;
    for (const QString &folder : std::as_const(m_folders)) {
        for (const QFileInfo &f : QDir(folder).entryInfoList(PHOTO_TYPES, QDir::Files, QDir::Time | QDir::Reversed)) {
            if (f.lastModified().toMSecsSinceEpoch() < since || sent.contains(f.filePath())) {
                continue;
            }
            // Not yet sent ones are tried again with the next batch.
            if (agent()->sendFile("kdeconnect.share.request", {{"filename", f.fileName()}, {"kind", "photo"}}, f.filePath())) {
                sent.append(f.filePath());
                changed = true;
            }
        }
    }
    if (changed) {
        while (sent.size() > MaxRemembered) {
            sent.removeFirst();
        }
        state.setValue(key + "/sent", sent);
    }
}
