#pragma once

#include <QString>
#include <QStringList>

namespace Sandbox {
// Starts an installed app in its sandbox and stays with it until it exits,
// serving its permission broker. command, when given, runs that instead of
// the app (development: "wild-apps run ID -- sh -c 'ls ~'"). background
// starts the app's windowless receiver (its manifest's background
// arguments); extraArgs go after the app's own arguments (a share folder).
// Returns the app's exit code.
int run(const QString &id, const QStringList &command, bool background = false,
        const QStringList &extraArgs = {});
}
