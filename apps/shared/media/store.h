#pragma once

#include <QObject>
#include <QVariant>

// What the person keeps in the app, on the phone only: subscriptions,
// playlists, the library, history and settings. One small JSON file per
// name in the app's data folder (inside the sandbox, ~ is the app's own),
// written atomically so a crash never leaves half a file.
class Store : public QObject
{
    Q_OBJECT
public:
    explicit Store(QObject *parent = nullptr);

    Q_INVOKABLE QVariant load(const QString &name, const QVariant &fallback = {}) const;
    Q_INVOKABLE bool save(const QString &name, const QVariant &value);
    Q_INVOKABLE QString path(const QString &name) const;
    // Bytes used by the app's cache and data folders.
    Q_INVOKABLE qint64 usage(const QString &which) const;
    Q_INVOKABLE void clearCache();

signals:
    void saved(const QString &name);
};
