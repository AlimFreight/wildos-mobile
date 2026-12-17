#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

// Platform level this runtime provides (docs/platform.md). Apps whose
// manifest asks for a higher level are refused.
constexpr int kPlatformLevel = 2;

// The permissions a manifest may name (level 2). Anything else is refused.
extern const QStringList kKnownPermissions;
// Permissions asked for at first use through the shell's prompt; the rest
// are granted at install and shown in the Store.
extern const QStringList kPromptedPermissions;

namespace Paths {
QString appsRoot();          // ~/.local/share/wildos/apps
QString appDir(const QString &id);
QString currentDir(const QString &id); // .../current, the installed version
QString dataDir(const QString &id);    // ~/.local/share/wildos/app-data/ID
QString cacheRoot();         // ~/.cache/wildos/apps
QString repoCache(const QString &repo);
QString desktopFile(const QString &id);
QString runtimeDir(const QString &id); // $XDG_RUNTIME_DIR/wild-apps/ID
// One directory per running instance, so a second instance (the window
// beside a background receiver) never pulls the first one's sockets away.
QString instanceDir(const QString &id, qint64 pid); // runtimeDir/PID
QString grantsFile(const QString &id); // folders the person picked to keep
QString sharedDir(const QString &id);  // dataDir/Shared, where shares land
}

// A repository the phone trusts: a static URL, its mirrors, the channel
// it follows and the offline root keys its signing keys must be certified
// by (docs/store-hosting.md).
struct Repo
{
    QString name;
    QString title;
    QString url;       // ends with "/"
    QStringList mirrors; // tried in order when url fails; each ends with "/"
    QString channel;   // "stable" unless the file says otherwise
    QList<QByteArray> roots; // Ed25519 public keys, PEM
    QString revocationsFile; // shipped with the system, optional
    bool official = false; // a Wild OS repository: its trust badges are shown
    QString source;    // the config file it came from
};

QList<Repo> loadRepos();

// Where the person's own repositories live (~/.config/wildos/apps/repos.d).
QString userReposDir();

// The repository an app was installed from, or empty for a sideloaded app
// or one installed before the runtime kept this.
QString installedFrom(const QString &id);

namespace Crypto {
QByteArray sha256Hex(const QByteArray &data);
QByteArray sha256FileHex(const QString &path);
// Ed25519 over the whole message; signature is the raw 64 bytes.
bool verify(const QByteArray &publicKeyPem, const QByteArray &message, const QByteArray &signature);
}

// A valid application id: reverse domain, letters, digits, dots,
// underscores and dashes, at least three parts. It names directories, so
// nothing that could escape one gets through.
bool validAppId(const QString &id);

// Arguments a manifest gives for a role: "background" (the windowless
// receiver, default --background) and "share" (default --share).
QStringList manifestArgs(const QJsonObject &manifest, const QString &role);

// Checks a manifest against this runtime; returns an error or empty.
QString checkManifest(const QJsonObject &manifest);

qint64 directorySize(const QString &path);

QJsonObject readJsonFile(const QString &path, QString *error = nullptr);
bool writeJsonFile(const QString &path, const QJsonObject &object);

// Machine-readable lines for the Store: {"event": ..., ...}.
void emitEvent(const QString &event, const QJsonObject &fields = {});
void setJsonOutput(bool on);
bool jsonOutput();
void fail(const QString &message); // prints and exits 1
