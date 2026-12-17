#include "installer.h"

#include "common.h"
#include "lifecycle.h"
#include "repos.h"
#include "trust.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>
#include <QSysInfo>
#include <QTemporaryDir>

#include <unistd.h>

namespace {

void removeTree(const QString &path);

QString hostArch()
{
    const QString cpu = QSysInfo::currentCpuArchitecture();
    if (cpu == u"x86_64") {
        return QStringLiteral("amd64");
    }
    if (cpu == u"arm64") {
        return QStringLiteral("arm64");
    }
    return cpu;
}

// Lists the bundle and refuses anything but plain files and directories
// under manifest.json and files/, so unpacking cannot write outside the
// app's directory or plant links and device nodes.
QString checkEntries(const QString &bundle)
{
    QProcess tar;
    tar.start("tar", {"-tvzf", bundle});
    if (!tar.waitForFinished(60000) || tar.exitCode() != 0) {
        return QStringLiteral("the bundle is not a readable archive");
    }
    bool sawManifest = false;
    for (const QByteArray &raw : tar.readAllStandardOutput().split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.isEmpty()) {
            continue;
        }
        const QChar type = line.at(0);
        if (type != '-' && type != 'd') {
            return QStringLiteral("the bundle holds a link or special file");
        }
        // "-rw-r--r-- owner/group size date time path"
        const QString path = line.section(' ', 5, -1, QString::SectionSkipEmpty);
        QString clean = path;
        if (clean.startsWith("./")) {
            clean = clean.mid(2);
        }
        if (clean.startsWith('/') || clean.split('/').contains("..")) {
            return QStringLiteral("the bundle has a path outside itself");
        }
        if (clean == u"manifest.json") {
            sawManifest = true;
        } else if (!clean.isEmpty() && clean != u"files/" && !clean.startsWith(u"files/")) {
            return QStringLiteral("the bundle has an unexpected file %1").arg(clean);
        }
        // Platform libraries come from the phone, never from the app: a
        // bundled copy would miss the phone's security updates.
        const QString name = clean.section('/', -1);
        if (name.startsWith(u"libQt6") || clean.startsWith(u"files/qml/Qt") || clean.startsWith(u"files/qml/Wild/")) {
            return QStringLiteral("the bundle carries its own copy of a platform library (%1)").arg(clean);
        }
    }
    return sawManifest ? QString() : QStringLiteral("the bundle has no manifest");
}

bool switchCurrent(const QString &id, const QString &version)
{
    const QString dir = Paths::appDir(id);
    const QString tmp = dir + "/.current.new";
    QFile::remove(tmp);
    if (::symlink(version.toUtf8().constData(), tmp.toUtf8().constData()) != 0) {
        return false;
    }
    // rename() over the old link swaps it in one step: a launch at the same
    // moment sees the old version or the new one, never neither.
    return ::rename(tmp.toUtf8().constData(), Paths::currentDir(id).toUtf8().constData()) == 0;
}

QString currentVersion(const QString &id)
{
    return QFileInfo(Paths::currentDir(id)).symLinkTarget().section('/', -1);
}

// Keeps the running version and the one before it, for rollback.
void prune(const QString &id)
{
    const QString current = currentVersion(id);
    QFile prevFile(Paths::appDir(id) + "/previous");
    QString previous;
    if (prevFile.open(QIODevice::ReadOnly)) {
        previous = QString::fromUtf8(prevFile.readAll()).trimmed();
    }
    for (const QFileInfo &fi : QDir(Paths::appDir(id)).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (fi.isSymLink() || fi.fileName() == current || fi.fileName() == previous) {
            continue;
        }
        QDir(fi.absoluteFilePath()).removeRecursively();
    }
}

void writeLauncher(const QString &id, const QJsonObject &m)
{
    const QString current = Paths::currentDir(id);
    const QString icon = m.value("icon").toString();
    QString iconName = id;
    if (!icon.isEmpty() && !icon.contains("..")) {
        const QString suffix = QFileInfo(icon).suffix() == u"svg" ? "scalable" : "128x128";
        const QString target = QDir::homePath() + "/.local/share/icons/hicolor/" + suffix + "/apps/" + id + "."
                               + QFileInfo(icon).suffix();
        QDir().mkpath(QFileInfo(target).absolutePath());
        QFile::remove(target);
        QFile::copy(current + "/files/" + icon, target);
    }
    QString text;
    text += "[Desktop Entry]\nType=Application\n";
    text += "Name=" + m.value("name").toString().simplified() + "\n";
    if (!m.value("summary").toString().isEmpty()) {
        text += "Comment=" + m.value("summary").toString().simplified() + "\n";
    }
    text += "Exec=wild-apps run " + id + "\n";
    text += "Icon=" + iconName + "\n";
    text += "Terminal=false\nStartupWMClass=" + id + "\nX-WildOS-App=true\n";
    QDir().mkpath(QFileInfo(Paths::desktopFile(id)).absolutePath());
    QSaveFile f(Paths::desktopFile(id));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(text.toUtf8());
        f.commit();
    }
}

// Unpacks a checked bundle into the app's directory and makes it current.
QJsonObject unpack(const QString &bundle, const QJsonObject &expected)
{
    if (const QString e = checkEntries(bundle); !e.isEmpty()) {
        fail(e);
    }
    QDir().mkpath(Paths::appsRoot());
    // A killed install leaves its staging directory behind; clear old ones.
    for (const QFileInfo &old : QDir(Paths::appsRoot()).entryInfoList({".staging-*"}, QDir::Dirs | QDir::Hidden)) {
        if (old.lastModified().secsTo(QDateTime::currentDateTime()) > 3600) {
            removeTree(old.absoluteFilePath());
        }
    }
    QTemporaryDir staging(Paths::appsRoot() + "/.staging-XXXXXX");
    if (!staging.isValid()) {
        fail(QStringLiteral("cannot unpack: %1").arg(staging.errorString()));
    }
    QProcess tar;
    tar.start("tar", {"-xzf", bundle, "-C", staging.path(), "--no-same-owner", "--no-same-permissions",
                      "--no-overwrite-dir"});
    if (!tar.waitForFinished(300000) || tar.exitCode() != 0) {
        fail(QStringLiteral("cannot unpack the bundle"));
    }
    QString error;
    const QJsonObject m = readJsonFile(staging.path() + "/manifest.json", &error);
    if (const QString e = error.isEmpty() ? checkManifest(m) : error; !e.isEmpty()) {
        fail(e);
    }
    const QString id = m.value("id").toString();
    if (!expected.isEmpty() && (expected.value("id").toString() != id
                                || expected.value("versionCode").toInt() != m.value("versionCode").toInt())) {
        fail(QStringLiteral("the bundle is not the app the repository lists"));
    }
    const QString arch = m.value("arch").toString();
    if (arch != u"any" && arch != hostArch()) {
        fail(QStringLiteral("built for %1, this phone is %2").arg(arch, hostArch()));
    }
    const QString exec = staging.path() + "/files/" + m.value("exec").toString();
    if (!QFileInfo(exec).isFile()) {
        fail(QStringLiteral("the bundle has no %1").arg(m.value("exec").toString()));
    }

    const QString version = QString::number(m.value("versionCode").toInt());
    const QString target = Paths::appDir(id) + "/" + version;
    const QString before = currentVersion(id);
    removeTree(target);
    QDir().mkpath(Paths::appDir(id));
    if (!QDir().rename(staging.path(), target)) {
        fail(QStringLiteral("cannot move the app into place"));
    }
    staging.setAutoRemove(false);
    // Read only: the files are the signed bundle and stay that way.
    QProcess::execute("chmod", {"-R", "a-w", target});
    if (!switchCurrent(id, version)) {
        fail(QStringLiteral("cannot switch to the new version"));
    }
    if (!before.isEmpty() && before != version) {
        QSaveFile prev(Paths::appDir(id) + "/previous");
        if (prev.open(QIODevice::WriteOnly)) {
            prev.write(before.toUtf8());
            prev.commit();
        }
    }
    prune(id);
    QDir().mkpath(Paths::dataDir(id));
    writeLauncher(id, m);
    return m;
}

void removeTree(const QString &path)
{
    if (!QFileInfo::exists(path)) {
        return;
    }
    // Installed versions are read only (see unpack); give write back first.
    QProcess::execute("chmod", {"-R", "u+w", path});
    QDir(path).removeRecursively();
}

} // namespace

void Installer::install(const QString &id, bool allowOlder)
{
    const QJsonObject entry = Repos::find(id);
    if (entry.isEmpty()) {
        fail(QStringLiteral("%1 is not in any repository").arg(id));
    }
    const QJsonObject current = manifest(id);
    const int have = current.value("versionCode").toInt();
    const int offered = entry.value("versionCode").toInt();
    if (have == offered) {
        emitEvent("done", {{"id", id}, {"installedSize", double(directorySize(Paths::currentDir(id)))}});
        return;
    }
    if (have > offered && !allowOlder) {
        fail(QStringLiteral("the repository offers an older version than the one installed"));
    }
    if (entry.value("platform").toInt() > kPlatformLevel) {
        fail(QStringLiteral("needs a newer Wild OS"));
    }

    Repo repo;
    for (const Repo &r : loadRepos()) {
        if (r.name == entry.value("repo").toString()) {
            repo = r;
        }
    }
    // Updates come from the source the app came from, or from Wild OS: a
    // source the person added for one app must not be able to replace
    // another source's app by listing the same id.
    const QString from = installedFrom(id);
    if (have > 0 && !from.isEmpty() && from != repo.name && !repo.official) {
        fail(QStringLiteral("%1 came from another source, so %2 cannot update it").arg(id, repo.title));
    }
    QString error;
    emitEvent("progress", {{"id", id}, {"fraction", 0.0}});
    const QByteArray bundle = Repos::fetchFrom(repo, entry.value("bundle").toString(), &error, [&](qint64 got, qint64 total) {
        if (total > 0) {
            emitEvent("progress", {{"id", id}, {"fraction", 0.9 * double(got) / double(total)}});
        }
    });
    if (bundle.isEmpty()) {
        fail(QStringLiteral("download failed: %1").arg(error));
    }
    const QByteArray sha = Crypto::sha256Hex(bundle);
    if (sha != entry.value("sha256").toString().toLatin1()) {
        fail(QStringLiteral("the download does not match the signed index"));
    }
    // The bundle's own signature must come from the key that signs the
    // index, so a bundle signed with a revoked or retired key is refused
    // even when its hash is listed.
    const QByteArray sig = Repos::fetchFrom(repo, entry.value("signature").toString(), &error);
    QJsonObject statement;
    if (sig.isEmpty()
        || !Trust::checkBundle(sig, sha, repo, Trust::revocations(repo), entry.value("signedBy").toString(),
                               &statement, &error)) {
        fail(QStringLiteral("the bundle is not signed by %1: %2").arg(repo.title, error));
    }
    QTemporaryDir tmp;
    const QString file = tmp.path() + "/bundle.wapp";
    QFile f(file);
    if (!f.open(QIODevice::WriteOnly) || f.write(bundle) != bundle.size()) {
        fail(QStringLiteral("there is not enough space on this phone"));
    }
    f.close();
    emitEvent("progress", {{"id", id}, {"fraction", 0.95}});
    unpack(file, entry);
    QSaveFile origin(Paths::appDir(id) + "/repo");
    if (origin.open(QIODevice::WriteOnly)) {
        origin.write(repo.name.toUtf8());
        origin.commit();
    }
    emitEvent("done", {{"id", id}, {"installedSize", double(directorySize(Paths::currentDir(id)))}});
}

QString Installer::checkFile(const QString &bundlePath, QString *repoTitle)
{
    // FILE.wapp.sig, or the name a repository gives it (FILE.wapp.KEYID.sig).
    const QFileInfo fi(bundlePath);
    QStringList sigs = {bundlePath + ".sig"};
    for (const QFileInfo &other : QDir(fi.absolutePath()).entryInfoList({fi.fileName() + ".*.sig"}, QDir::Files)) {
        sigs.append(other.absoluteFilePath());
    }
    if (!fi.isFile()) {
        return QStringLiteral("cannot read %1").arg(bundlePath);
    }
    const QByteArray sha = Crypto::sha256FileHex(bundlePath);
    QString why = QStringLiteral("it has no .sig file beside it");
    for (const QString &sigPath : sigs) {
        QFile s(sigPath);
        if (!s.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QByteArray sig = s.readAll();
        for (const Repo &r : loadRepos()) {
            QJsonObject statement;
            QString error;
            // A bundle on its own carries its signer's certificate, so it
            // checks against the pinned root with nothing fetched.
            if (Trust::checkBundle(sig, sha, r, Trust::revocations(r), QString(), &statement, &error)) {
                *repoTitle = r.title;
                return {};
            }
            why = error;
        }
    }
    return QStringLiteral("the bundle is not signed by any repository this phone trusts (%1)").arg(why);
}

void Installer::installFile(const QString &bundlePath)
{
    QString title;
    if (const QString e = checkFile(bundlePath, &title); !e.isEmpty()) {
        fail(e);
    }
    const QJsonObject m = unpack(bundlePath, {});
    emitEvent("done", {{"id", m.value("id")}, {"installedSize", double(directorySize(Paths::currentDir(m.value("id").toString())))}});
}

void Installer::remove(const QString &id, bool purge)
{
    if (!validAppId(id) || !QFileInfo::exists(Paths::appDir(id))) {
        fail(QStringLiteral("%1 is not installed").arg(id));
    }
    // Its receiver goes first, so nothing runs from files about to vanish.
    Lifecycle::stopReceiver(id);
    QFile::remove(Paths::desktopFile(id));
    for (const char *dir : {"scalable", "128x128"}) {
        for (const char *ext : {".svg", ".png"}) {
            QFile::remove(QDir::homePath() + "/.local/share/icons/hicolor/" + dir + "/apps/" + id + ext);
        }
    }
    removeTree(Paths::appDir(id));
    if (purge) {
        QDir(Paths::dataDir(id)).removeRecursively();
    }
    emitEvent("done", {{"id", id}});
}

void Installer::rollback(const QString &id)
{
    QFile prevFile(Paths::appDir(id) + "/previous");
    if (!prevFile.open(QIODevice::ReadOnly)) {
        fail(QStringLiteral("there is no earlier version of %1 on this phone").arg(id));
    }
    const QString previous = QString::fromUtf8(prevFile.readAll()).trimmed();
    prevFile.close();
    const QString before = currentVersion(id);
    if (previous.isEmpty() || !QFileInfo::exists(Paths::appDir(id) + "/" + previous) || !switchCurrent(id, previous)) {
        fail(QStringLiteral("there is no earlier version of %1 on this phone").arg(id));
    }
    QSaveFile prev(Paths::appDir(id) + "/previous");
    if (prev.open(QIODevice::WriteOnly)) {
        prev.write(before.toUtf8());
        prev.commit();
    }
    writeLauncher(id, manifest(id));
    emitEvent("done", {{"id", id}, {"versionCode", previous.toInt()}});
}

QJsonObject Installer::manifest(const QString &id)
{
    if (!validAppId(id)) {
        return {};
    }
    return readJsonFile(Paths::currentDir(id) + "/manifest.json");
}

QJsonArray Installer::installed()
{
    QJsonArray out;
    for (const QFileInfo &fi : QDir(Paths::appsRoot()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString id = fi.fileName();
        QJsonObject m = manifest(id);
        if (m.isEmpty()) {
            continue;
        }
        m.insert("installedSize", double(directorySize(QFileInfo(Paths::currentDir(id)).canonicalFilePath())));
        m.insert("dataSize", double(directorySize(Paths::dataDir(id))));
        m.insert("iconPath", QFileInfo(Paths::currentDir(id) + "/files/" + m.value("icon").toString()).canonicalFilePath());
        m.insert("canRollback", QFileInfo::exists(Paths::appDir(id) + "/previous"));
        m.insert("repo", installedFrom(id));
        out.append(m);
    }
    return out;
}
