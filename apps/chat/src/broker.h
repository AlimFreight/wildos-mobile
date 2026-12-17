#pragma once

// The runtime's permission broker (docs/platform.md): the only way from the
// sandbox to the camera and the microphone. One JSON line out, one back,
// sometimes with a file descriptor. Run on a thread of its own, since the
// person may take a while over the prompt.

#include <QJsonObject>
#include <QObject>

#include <functional>

namespace Broker {
bool available();
// done(reply, fd) on context's thread; fd is -1 when none came, and is the
// caller's to close.
void call(QObject *context, const QJsonObject &request, std::function<void(const QJsonObject &, int)> done);
}
