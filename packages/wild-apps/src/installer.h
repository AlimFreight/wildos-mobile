#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace Installer {
// Installs or updates an app from the repositories. allowOlder is for an
// explicit rollback to what a repository now offers; otherwise only a
// higher versionCode replaces what is installed.
void install(const QString &id, bool allowOlder = false);
// Installs a bundle file with its .sig beside it, checked against every
// trusted repository's root (sideloading a single app).
void installFile(const QString &bundlePath);
// Checks a bundle file and its .sig; returns an error, or empty with the
// repository whose root it checks against in *repoTitle.
QString checkFile(const QString &bundlePath, QString *repoTitle);
// Removes the app and its launcher entry. The app's data stays unless purge.
void remove(const QString &id, bool purge);
// Goes back to the version that was installed before the last update.
void rollback(const QString &id);
// Installed apps: manifest fields, installedSize and dataSize in bytes.
QJsonArray installed();
QJsonObject manifest(const QString &id);
}
