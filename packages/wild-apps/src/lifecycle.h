#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

// What happens around an app's sandbox: starting it in its own systemd
// scope, its background receiver, shares into it, the folders the person
// picked for it, and clearing up after instances that died.
namespace Lifecycle {

// Starts `wild-apps run ID ARGS` in app-wild-ID-N.scope under app.slice,
// the name the shell gives the apps it starts (D57), so wildos-perfd treats
// the app as itself and not as whatever started it. Returns false if
// systemd-run could not be started.
bool launch(const QString &id, const QStringList &args = {});

// The systemd name for an app id, escaped as the shell does it.
QString unitName(const QString &id);

// Background receivers (docs/platform.md, "Running in the background").
// Allowed when the manifest asks for "background" and the person has not
// turned it off in Settings.
bool backgroundAllowed(const QString &id);
void setBackground(const QString &id, bool on);
bool receiverRunning(const QString &id);
void startReceiver(const QString &id);
void stopReceiver(const QString &id);
// At login: every allowed receiver that is not running yet.
void startAllReceivers();
// For Settings: [{id, name, allowed, running, cpuSeconds, memory, restarts}].
QJsonArray backgroundList();

// Apps whose manifest takes shares of any of these MIME types:
// [{id, name, icon, mime}].
QJsonArray shareTargets(const QStringList &mimeTypes);
// Copies the files (and a text, if any) into the app's Shared folder and
// opens the app with its share arguments and that folder (~/Shared/STAMP
// as the app sees it). Returns the folder on the phone, or fails.
QString share(const QString &id, const QStringList &files, const QString &text);

// Folders the person chose to give the app for good (the picker's
// "Keep access"); bound into its sandbox at every start.
QStringList grants(const QString &id);
void addGrant(const QString &id, const QString &path);
void removeGrant(const QString &id, const QString &path);

// Removes runtime directories of instances that are gone, and stops D-Bus
// filters left without their instance.
void sweep();
}
