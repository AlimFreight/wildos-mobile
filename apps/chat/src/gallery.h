#pragma once

// Files in and out of the sandbox. The app sees none of the person's
// folders: what they pick in the platform's picker arrives as open files,
// what another app shares arrives as a folder under ~/Shared, and saving
// writes into a file the picker opened. Picked files are copied into the
// app's cache before sending, since TDLib uploads in the background, after
// the picker has let go of them.

#include <QObject>
#include <QUrl>
#include <QVariantList>

class Gallery : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    // Copies picked files (file:///proc/self/fd/N) to the cache under their
    // own names; returns the copies' paths.
    Q_INVOKABLE QStringList importPicked(const QStringList &urls, const QStringList &names);
    // Writes a file the app has into one the picker opened for saving.
    Q_INVOKABLE bool copyTo(const QUrl &from, const QUrl &to);
    // What was shared into the app: its files, and any text.
    Q_INVOKABLE QStringList sharedFiles(const QString &dir) const;
    Q_INVOKABLE QString sharedText(const QString &dir) const;
};
