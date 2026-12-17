#include "common.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>

#include <openssl/evp.h>
#include <openssl/pem.h>

#include <cstdio>
#include <cstdlib>

const QStringList kKnownPermissions = {
    "network", "audio", "notifications", "background", "camera", "microphone", "location", "vpn",
    "files:documents", "files:downloads", "files:music", "files:pictures", "files:videos"};
const QStringList kPromptedPermissions = {"camera", "microphone", "location", "vpn"};

static QString home()
{
    return QDir::homePath();
}

QString Paths::appsRoot()
{
    return home() + "/.local/share/wildos/apps";
}
QString Paths::appDir(const QString &id)
{
    return appsRoot() + "/" + id;
}
QString Paths::currentDir(const QString &id)
{
    return appDir(id) + "/current";
}
QString Paths::dataDir(const QString &id)
{
    return home() + "/.local/share/wildos/app-data/" + id;
}
QString Paths::cacheRoot()
{
    return home() + "/.cache/wildos/apps";
}
QString Paths::repoCache(const QString &repo)
{
    return cacheRoot() + "/repos/" + repo;
}
QString Paths::desktopFile(const QString &id)
{
    return home() + "/.local/share/applications/" + id + ".desktop";
}
QString Paths::runtimeDir(const QString &id)
{
    QString run = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (run.isEmpty()) {
        run = QDir::tempPath();
    }
    return run + "/wild-apps/" + id;
}
QString Paths::instanceDir(const QString &id, qint64 pid)
{
    return runtimeDir(id) + "/" + QString::number(pid);
}
QString Paths::grantsFile(const QString &id)
{
    return home() + "/.local/share/wildos/apps/" + id + "/grants.json";
}
QString Paths::sharedDir(const QString &id)
{
    return dataDir(id) + "/Shared";
}

// Repositories come from /usr/share/wild-apps/repos.d (shipped by packages),
// /etc/wild-apps/repos.d (the device owner or maker) and the user's own
// ~/.config/wildos/apps/repos.d (sideloading). A later file with the same
// name replaces an earlier one. Only the first two can mark a repository
// official, so a sideloaded repository never shows Wild OS trust badges.
QList<Repo> loadRepos()
{
    struct Dir { QString path; bool system; };
    const QList<Dir> dirs = {{"/usr/share/wild-apps/repos.d", true},
                             {"/etc/wild-apps/repos.d", true},
                             {userReposDir(), false}};
    QMap<QString, Repo> byName;
    for (const Dir &d : dirs) {
        for (const QFileInfo &fi : QDir(d.path).entryInfoList({"*.conf"}, QDir::Files, QDir::Name)) {
            QSettings s(fi.absoluteFilePath(), QSettings::IniFormat);
            s.beginGroup("Repo");
            Repo r;
            r.name = fi.completeBaseName();
            r.title = s.value("Title", r.name).toString();
            const auto slash = [](QString u) { return u.endsWith('/') ? u : u + '/'; };
            const auto local = [&](const QString &p) {
                return p.isEmpty() || QFileInfo(p).isAbsolute() ? p : fi.absolutePath() + "/" + p;
            };
            r.url = slash(s.value("Url").toString());
            for (const QString &m : s.value("Mirrors").toString().split(',', Qt::SkipEmptyParts)) {
                r.mirrors.append(slash(m.trimmed()));
            }
            r.channel = s.value("Channel", "stable").toString();
            // Root= lists the pinned root keys, comma separated, so a new
            // root can ship beside the old one before the old one goes.
            // Key= is what format 1 entries called a repository's one key.
            const QString roots = s.value("Root", s.value("Key")).toString();
            for (const QString &key : roots.split(',', Qt::SkipEmptyParts)) {
                QFile kf(local(key.trimmed()));
                if (kf.open(QIODevice::ReadOnly)) {
                    r.roots.append(kf.readAll());
                }
            }
            r.revocationsFile = local(s.value("Revocations").toString());
            if (r.url.size() < 2 || r.roots.isEmpty() || !QRegularExpression("^[a-z]+$").match(r.channel).hasMatch()) {
                qWarning("wild-apps: %s: needs Url, a channel and a readable Root key", qPrintable(fi.filePath()));
                continue;
            }
            r.official = d.system && s.value("Official", false).toBool();
            r.source = fi.absoluteFilePath();
            byName.insert(r.name, r);
        }
    }
    return byName.values();
}

QString userReposDir()
{
    return home() + "/.config/wildos/apps/repos.d";
}

QString installedFrom(const QString &id)
{
    QFile f(Paths::appDir(id) + "/repo");
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

QByteArray Crypto::sha256Hex(const QByteArray &data)
{
    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned int len = 0;
    EVP_Digest(data.constData(), size_t(data.size()), md, &len, EVP_sha256(), nullptr);
    return QByteArray(reinterpret_cast<const char *>(md), int(len)).toHex();
}

QByteArray Crypto::sha256FileHex(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
    while (!f.atEnd()) {
        const QByteArray chunk = f.read(1 << 16);
        EVP_DigestUpdate(ctx, chunk.constData(), size_t(chunk.size()));
    }
    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned int len = 0;
    EVP_DigestFinal_ex(ctx, md, &len);
    EVP_MD_CTX_free(ctx);
    return QByteArray(reinterpret_cast<const char *>(md), int(len)).toHex();
}

bool Crypto::verify(const QByteArray &publicKeyPem, const QByteArray &message, const QByteArray &signature)
{
    if (signature.size() != 64) {
        return false;
    }
    BIO *bio = BIO_new_mem_buf(publicKeyPem.constData(), int(publicKeyPem.size()));
    EVP_PKEY *key = PEM_read_bio_PUBKEY(bio, nullptr, nullptr, nullptr);
    BIO_free(bio);
    if (!key || EVP_PKEY_get_base_id(key) != EVP_PKEY_ED25519) {
        EVP_PKEY_free(key);
        return false;
    }
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    bool ok = EVP_DigestVerifyInit(ctx, nullptr, nullptr, nullptr, key) == 1
              && EVP_DigestVerify(ctx, reinterpret_cast<const unsigned char *>(signature.constData()),
                                  size_t(signature.size()),
                                  reinterpret_cast<const unsigned char *>(message.constData()),
                                  size_t(message.size())) == 1;
    EVP_MD_CTX_free(ctx);
    EVP_PKEY_free(key);
    return ok;
}

bool validAppId(const QString &id)
{
    static const QRegularExpression re(
        QStringLiteral("^[A-Za-z][A-Za-z0-9_-]*(\\.[A-Za-z0-9_-]+){2,}$"));
    return id.size() <= 255 && re.match(id).hasMatch();
}

QString checkManifest(const QJsonObject &m)
{
    if (m.value("format").toInt() != 1) {
        return QStringLiteral("unknown manifest format");
    }
    if (!validAppId(m.value("id").toString())) {
        return QStringLiteral("invalid app id");
    }
    if (m.value("name").toString().isEmpty() || m.value("version").toString().isEmpty()
        || m.value("versionCode").toInt() < 1) {
        return QStringLiteral("manifest needs name, version and versionCode");
    }
    if (m.value("platform").toInt() > kPlatformLevel) {
        return QStringLiteral("needs platform level %1; this phone has %2")
            .arg(m.value("platform").toInt()).arg(kPlatformLevel);
    }
    const QString exec = m.value("exec").toString();
    if (exec.isEmpty() || exec.startsWith('/') || exec.contains("..")) {
        return QStringLiteral("manifest exec must be a path inside the bundle");
    }
    for (const QJsonValue &p : m.value("permissions").toArray()) {
        if (!kKnownPermissions.contains(p.toString())) {
            return QStringLiteral("unknown permission %1").arg(p.toString());
        }
    }
    for (const char *role : {"background", "share"}) {
        if (!m.contains(role)) {
            continue;
        }
        const QJsonObject o = m.value(role).toObject();
        for (const char *key : {"args", "receiver"}) {
            for (const QJsonValue &a : o.value(key).toArray()) {
                if (!a.isString()) {
                    return QStringLiteral("manifest %1 arguments must be strings").arg(role);
                }
            }
        }
        for (const QJsonValue &t : o.value("mime").toArray()) {
            if (!t.toString().contains('/')) {
                return QStringLiteral("manifest share mime types look like image/*");
            }
        }
    }
    bool background = false;
    for (const QJsonValue &p : m.value("permissions").toArray()) {
        background = background || p.toString() == u"background";
    }
    if (m.contains("background") && !background) {
        return QStringLiteral("a background receiver needs the background permission");
    }
    return {};
}

QStringList manifestArgs(const QJsonObject &manifest, const QString &role)
{
    const QJsonObject o = manifest.value(role).toObject();
    // "receiver" is the name the first proposal used (Zignal's manifest).
    const QString key = o.contains("args") ? QStringLiteral("args")
                        : (role == u"background" && o.contains("receiver")) ? QStringLiteral("receiver")
                                                                             : QString();
    QStringList out;
    for (const QJsonValue &a : o.value(key).toArray()) {
        out << a.toString();
    }
    if (key.isEmpty()) {
        out << (role == u"background" ? QStringLiteral("--background") : QStringLiteral("--share"));
    }
    return out;
}

qint64 directorySize(const QString &path)
{
    qint64 total = 0;
    QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        total += it.fileInfo().size();
    }
    return total;
}

QJsonObject readJsonFile(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("cannot read %1").arg(path);
        }
        return {};
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) {
            *error = QStringLiteral("%1: %2").arg(path, pe.errorString());
        }
        return {};
    }
    return doc.object();
}

bool writeJsonFile(const QString &path, const QJsonObject &object)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    f.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    return f.commit();
}

static bool s_json = false;

void setJsonOutput(bool on)
{
    s_json = on;
}

bool jsonOutput()
{
    return s_json;
}

void emitEvent(const QString &event, const QJsonObject &fields)
{
    if (!s_json) {
        return;
    }
    QJsonObject o = fields;
    o.insert("event", event);
    std::fputs(QJsonDocument(o).toJson(QJsonDocument::Compact).constData(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

void fail(const QString &message)
{
    if (s_json) {
        emitEvent("error", {{"message", message}});
    } else {
        std::fprintf(stderr, "wild-apps: %s\n", qPrintable(message));
    }
    std::exit(1);
}
