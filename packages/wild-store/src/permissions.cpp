#include "permissions.h"

#include <QHash>
#include <QStringList>
#include <QVariantMap>

namespace {

QVariantMap row(const QString &key, const QString &icon, const QString &title, const QString &detail, bool used)
{
    return {{"key", key}, {"icon", icon}, {"title", title}, {"detail", detail}, {"used", used}};
}

QString joinNames(const QStringList &names)
{
    if (names.size() <= 1) {
        return names.value(0);
    }
    return QStringList(names.mid(0, names.size() - 1)).join(", ") + " and " + names.last();
}

} // namespace

QVariantList Permissions::describe(const QJsonArray &permissions, const QJsonObject &uses)
{
    QStringList p;
    for (const QJsonValue &v : permissions) {
        p << v.toString();
    }
    auto because = [&uses](const QString &key, const QString &fallback) {
        const QString reason = uses.value(key).toString();
        return reason.isEmpty() ? fallback : reason;
    };

    QVariantList rows;
    const bool network = p.contains("network");
    rows << row("network", "globe", "Internet", network ? because("network", "Can connect to the internet") : "Not used",
                network);

    static const QHash<QString, QString> folderNames = {
        {"files:documents", "Documents"}, {"files:downloads", "Downloads"}, {"files:music", "Music"},
        {"files:pictures", "Pictures"}, {"files:videos", "Videos"}};
    QStringList folders;
    for (const QString &perm : std::as_const(p)) {
        if (folderNames.contains(perm)) {
            folders << folderNames.value(perm);
        }
    }
    if (folders.isEmpty()) {
        rows << row("files", "folder", "Files", "Not used", false);
    } else {
        const QString title = folders.size() == 1 ? "Your " + folders.first() + " folder only"
                                                  : "Your " + joinNames(folders) + " folders";
        rows << row("files", "folder", title, because("files", "Can open and save files there"), true);
    }

    // The three the sandbox never holds: they come through the platform's
    // broker, which asks the person the first time.
    const struct { const char *key; const char *icon; const char *title; } prompted[] = {
        {"camera", "camera", "Camera"}, {"microphone", "microphone", "Microphone"}, {"location", "location", "Location"}};
    for (const auto &r : prompted) {
        const bool has = p.contains(r.key);
        rows << row(r.key, r.icon, r.title,
                    has ? because(r.key, "Asks you the first time it needs it") : QStringLiteral("Not used"), has);
    }

    if (p.contains("audio")) {
        rows << row("audio", "speaker", "Sound", because("audio", "Plays sound"), true);
    }
    if (p.contains("background")) {
        rows << row("background", "restart", "Runs in the background",
                    because("background", "Keeps running after you close it. You can stop this in Settings"), true);
    }
    if (p.contains("notifications")) {
        rows << row("notifications", "bell", "Notifications", because("notifications", "Can show notifications"), true);
    }
    return rows;
}
