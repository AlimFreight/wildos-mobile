// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// One request to the Wild OS runtime's broker (WILD_BROKER, a socket that
// takes one JSON line and answers with one), for services the platform
// gives apps outside Wild.Platform's QML types.

#include <QJsonObject>
#include <QObject>

#include <functional>

namespace broker
{

bool available();
// Runs on a thread of its own, since the broker may be showing the person a
// prompt, and calls done on context's thread.
void call(QObject *context, const QJsonObject &request, const std::function<void(const QJsonObject &)> &done);

}
