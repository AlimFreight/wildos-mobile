#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QVariantList>

// Turns an app's manifest permissions (docs/platform.md) into the "What it
// can use" list: one row per permission with an icon name, a title, a
// plain detail and whether the app has it. Internet, files, camera,
// microphone and location always show, greyed when the app does not have
// them; sound and notifications only when it does. The app's own reasons
// (manifest "uses") are shown under what it has.
namespace Permissions {
QVariantList describe(const QJsonArray &permissions, const QJsonObject &uses);
}
