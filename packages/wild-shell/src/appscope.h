// Starts an app in its own systemd user scope, app-wild-<id>-<pid>.scope in
// app.slice, as gnome-shell does. wildos-perfd tells apps apart by these
// scopes (docs/performance.md): the one on screen gets the CPU, the rest
// are frozen in the background, and the low memory killer can close one
// without touching the shell. The scope also means that restarting the
// shell leaves every app running.
#pragma once

#include <QString>
#include <QStringList>

namespace AppScope {

// Starts program and moves it into the app's scope; returns false if it
// could not be started. The scope is asked for without waiting: the app
// runs at once and lands in its scope a moment later.
bool launch(const QString &desktopId, const QString &program, const QStringList &args,
            const QString &workingDirectory = QString());

// Stops every scope of the app (an app that ignored being closed from
// Recent apps, as Android ends it).
void stop(const QString &desktopId);

// systemd's unit name escaping (systemd-escape), as the scope name needs.
QString escape(const QString &name);

} // namespace AppScope
