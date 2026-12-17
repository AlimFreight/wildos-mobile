#include "repos.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUrl>

QByteArray Repos::fetch(const QString &url, QString *error, const std::function<void(qint64, qint64)> &progress,
                        bool *notFound)
{
    if (notFound) {
        *notFound = false;
    }
    const QUrl u(url);
    if (u.isLocalFile()) {
        QFile f(u.toLocalFile());
        if (!f.open(QIODevice::ReadOnly)) {
            *error = QStringLiteral("cannot read %1").arg(u.toLocalFile());
            if (notFound) {
                *notFound = !f.exists();
            }
            return {};
        }
        return f.readAll();
    }
    if (u.scheme() != u"https" && u.scheme() != u"http") {
        *error = QStringLiteral("unsupported address %1").arg(url);
        return {};
    }
    // Plain http is allowed because every byte is checked against a
    // signature; the transport adds privacy, not trust.
    static QNetworkAccessManager *nam = [] {
        auto *m = new QNetworkAccessManager(QCoreApplication::instance());
        // Nothing is kept between requests: no cookie jar, no cache, so a
        // server cannot hand a phone something to recognise it by later.
        m->setCookieJar(nullptr);
        m->setCache(nullptr);
        return m;
    }();
    QNetworkRequest req(u);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    req.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    req.setTransferTimeout(30000);
    // The same headers from every phone: a fixed user agent, and a fixed
    // language instead of the one Qt would take from the phone's locale.
    req.setHeader(QNetworkRequest::UserAgentHeader, "wild-apps");
    req.setRawHeader("Accept-Language", "*");
    QNetworkReply *reply = nam->get(req);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (progress) {
        QObject::connect(reply, &QNetworkReply::downloadProgress, &loop, progress);
    }
    loop.exec();
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        *error = reply->errorString();
        // S3-style hosts answer 403 for a missing object when listing is off.
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (notFound) {
            *notFound = status == 404 || status == 403 || status == 410;
        }
        return {};
    }
    return reply->readAll();
}

QByteArray Repos::fetchFrom(const Repo &repo, const QString &path, QString *error,
                            const std::function<void(qint64, qint64)> &progress, bool *notFound)
{
    QStringList bases = {repo.url};
    bases.append(repo.mirrors);
    bool allMissing = true;
    QString firstError;
    for (const QString &base : bases) {
        bool missing = false;
        QString e;
        const QByteArray data = fetch(base + path, &e, progress, &missing);
        if (!data.isEmpty()) {
            return data;
        }
        allMissing = allMissing && missing;
        if (firstError.isEmpty()) {
            firstError = e;
        }
    }
    *error = firstError;
    if (notFound) {
        *notFound = allMissing;
    }
    return {};
}

static bool save(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}

static QByteArray readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// A path inside the repository: relative, no way out of it.
static bool safeRelative(const QString &path)
{
    return !path.isEmpty() && !path.startsWith('/') && !path.contains("..") && !path.contains("://");
}

static bool validSha(const QString &sha)
{
    static const QRegularExpression re(QStringLiteral("^[0-9a-f]{64}$"));
    return re.match(sha).hasMatch();
}

// The repository's cache: revocations and state for the repository, the
// index, shards and icons per channel.
static QString channelCache(const Repo &repo)
{
    return Paths::repoCache(repo.name) + "/" + repo.channel;
}

static QString shardPath(const QString &sha)
{
    return QStringLiteral("shards/%1.json.gz").arg(sha);
}

QJsonObject Repos::probe(const Repo &repo, Trust::Cert *cert, QString *error)
{
    Trust::Revocations revoked;
    bool missing = false;
    const QByteArray rvData = fetchFrom(repo, "keys/revocations.json", error, {}, &missing);
    if (!rvData.isEmpty()) {
        if (!Trust::checkRevocations(repo, rvData, &revoked, error)) {
            return {};
        }
    } else if (!missing) {
        *error = QStringLiteral("cannot fetch the revocation list: %1").arg(*error);
        return {};
    }
    const QByteArray index = fetchFrom(repo, "channels/" + repo.channel + "/index.json", error);
    if (index.isEmpty()) {
        return {};
    }
    const QJsonObject body = Trust::checkIndex(index, repo, revoked, cert, error);
    if (body.isEmpty()) {
        return {};
    }
    if (body.value("revocationsSerial").toInt() > revoked.serial) {
        *error = QStringLiteral("the repository has a newer revocation list than this phone could fetch");
        return {};
    }
    return body;
}

QString Repos::refreshOne(const Repo &repo)
{
    const QString dir = channelCache(repo);
    Trust::State state = Trust::loadState(repo);
    Trust::Revocations revoked = Trust::revocations(repo);

    // The revocation list first, so a key revoked since the last refresh
    // is refused in the index that follows.
    QString error;
    bool missing = false;
    const QByteArray rvData = Repos::fetchFrom(repo, "keys/revocations.json", &error, {}, &missing);
    if (!rvData.isEmpty()) {
        Trust::Revocations fetched;
        if (!Trust::checkRevocations(repo, rvData, &fetched, &error)) {
            return error;
        }
        // An older list than one already seen adds nothing and is not kept.
        if (fetched.serial >= state.revocationsSerial) {
            save(Paths::repoCache(repo.name) + "/revocations.json", rvData);
            state.revocationsSerial = fetched.serial;
        }
        revoked = Trust::revocations(repo);
    } else if (!missing || state.revocationsSerial > 0) {
        // Once a repository has published revocations, failing to fetch
        // them is a failure: a missing list could be a hidden revocation.
        return QStringLiteral("cannot fetch the revocation list: %1").arg(error);
    }

    const QByteArray index = Repos::fetchFrom(repo, "channels/" + repo.channel + "/index.json", &error);
    if (index.isEmpty()) {
        return error;
    }
    Trust::Cert cert;
    const QJsonObject body = Trust::checkIndex(index, repo, revoked, &cert, &error);
    if (body.isEmpty()) {
        return error;
    }
    // Rotation is one way: once a phone has accepted a newer signing key,
    // an index signed by an older one is refused even before it is revoked.
    if (cert.serial < state.certSerial) {
        return QStringLiteral("the index is signed by an older signing key (serial %1) than this phone has seen (%2)")
            .arg(cert.serial).arg(state.certSerial);
    }
    // Refuse an index older than the one already accepted, so nobody can
    // serve an old signed index to hold back a security update.
    const qint64 sequence = qint64(body.value("sequence").toDouble());
    const QByteArray cached = readFile(dir + "/index.json");
    if (sequence < state.sequence || (sequence == state.sequence && Trust::parse(cached).payload
                                                                        != Trust::parse(index).payload)) {
        return QStringLiteral("the index is older than the one this phone has");
    }
    if (body.value("revocationsSerial").toInt() > revoked.serial) {
        return QStringLiteral("the repository has a newer revocation list than this phone could fetch");
    }

    // Only shards this phone does not already hold are downloaded, so one
    // app changing costs the index and one shard.
    QSet<QString> wanted;
    for (const QJsonValue &v : body.value("shards").toArray()) {
        const QString sha = v.toObject().value("sha256").toString();
        if (!validSha(sha)) {
            return QStringLiteral("the index names a malformed shard");
        }
        wanted.insert(sha);
        const QString local = dir + "/" + shardPath(sha);
        if (QFileInfo::exists(local) && Crypto::sha256FileHex(local) == sha.toLatin1()) {
            continue;
        }
        const QByteArray data = Repos::fetchFrom(repo, shardPath(sha), &error);
        if (data.isEmpty() || Crypto::sha256Hex(data) != sha.toLatin1()) {
            return QStringLiteral("shard %1: %2").arg(v.toObject().value("name").toString(),
                                                     data.isEmpty() ? error : QStringLiteral("does not match the index"));
        }
        save(local, data);
    }
    // Saved only now that every shard it names is here: a phone always
    // holds one whole catalogue.
    save(dir + "/index.json", index);
    state.sequence = sequence;
    state.certSerial = qMax(state.certSerial, cert.serial);
    Trust::saveState(repo, state);
    for (const QFileInfo &fi : QDir(dir + "/shards").entryInfoList(QDir::Files)) {
        if (!wanted.contains(fi.fileName().section('.', 0, 0))) {
            QFile::remove(fi.absoluteFilePath());
        }
    }

    // Icons are small and shown offline, so they are kept with the index.
    for (const QJsonValue &v : Repos::available().value("apps").toArray()) {
        const QJsonObject app = v.toObject();
        if (app.value("repo").toString() != repo.name) {
            continue;
        }
        const QString icon = app.value("icon").toString();
        if (!safeRelative(icon)) {
            continue;
        }
        const QString local = dir + "/icons/" + app.value("id").toString() + "." + QFileInfo(icon).suffix();
        const QByteArray want = app.value("iconSha256").toString().toLatin1();
        if (QFileInfo::exists(local) && Crypto::sha256FileHex(local) == want) {
            continue;
        }
        QString iconError;
        const QByteArray data = Repos::fetchFrom(repo, icon, &iconError);
        // The index is signed and names each icon's hash, so a swapped
        // icon is caught like a swapped bundle.
        if (!data.isEmpty() && Crypto::sha256Hex(data) == want) {
            save(local, data);
        }
    }
    return {};
}

bool Repos::refresh(QStringList *errors)
{
    bool allOk = true;
    for (const Repo &repo : loadRepos()) {
        const QString error = refreshOne(repo);
        if (!error.isEmpty()) {
            errors->append(QStringLiteral("%1: %2").arg(repo.title, error));
            allOk = false;
        }
    }
    return allOk;
}

bool Repos::cachedIndex(const Repo &repo, QJsonObject *body, Trust::Cert *cert, QString *error)
{
    const QString dir = channelCache(repo);
    const QByteArray index = readFile(dir + "/index.json");
    if (index.isEmpty()) {
        *error = QStringLiteral("no catalogue yet");
        return false;
    }
    const Trust::State state = Trust::loadState(repo);
    *body = Trust::checkIndex(index, repo, Trust::revocations(repo), cert, error);
    if (body->isEmpty()) {
        return false;
    }
    if (cert->serial < state.certSerial) {
        *error = QStringLiteral("the cached index is signed by a retired key");
        *body = {};
        return false;
    }
    return true;
}

QJsonObject Repos::available()
{
    QMap<QString, QJsonObject> byId;
    QJsonArray featured;
    QJsonArray picks;
    for (const Repo &repo : loadRepos()) {
        const QString dir = channelCache(repo);
        QJsonObject index;
        Trust::Cert cert;
        QString error;
        if (!cachedIndex(repo, &index, &cert, &error)) {
            if (QFileInfo::exists(dir + "/index.json")) {
                qWarning("wild-apps: %s: %s", qPrintable(repo.title), qPrintable(error));
            }
            continue;
        }
        if (repo.official) {
            for (const QJsonValue &f : index.value("featured").toArray()) {
                featured.append(f);
            }
            for (const QJsonValue &p : index.value("picks").toArray()) {
                picks.append(p);
            }
        }
        for (const QJsonValue &sv : index.value("shards").toArray()) {
            const QString sha = sv.toObject().value("sha256").toString();
            const QString path = dir + "/" + shardPath(sha);
            const QByteArray raw = readFile(path);
            if (!validSha(sha) || Crypto::sha256Hex(raw) != sha.toLatin1()) {
                continue;
            }
            const QJsonObject shard = QJsonDocument::fromJson(Trust::gunzip(raw)).object();
            for (const QJsonValue &v : shard.value("apps").toArray()) {
                QJsonObject app = v.toObject();
                const QString id = app.value("id").toString();
                const QString bundle = app.value("bundle").toString();
                if (!validAppId(id) || !safeRelative(bundle) || !safeRelative(app.value("signature").toString())) {
                    continue;
                }
                app.insert("repo", repo.name);
                app.insert("repoTitle", repo.title);
                app.insert("official", repo.official);
                app.insert("channel", repo.channel);
                app.insert("signedBy", cert.keyId);
                if (!repo.official) {
                    app.remove("badges");
                }
                app.insert("bundleUrl", repo.url + bundle);
                const QString icon = dir + "/icons/" + id + "." + QFileInfo(app.value("icon").toString()).suffix();
                app.insert("iconPath", QFileInfo::exists(icon) ? icon : QString());
                QJsonArray shots;
                for (const QJsonValue &s : app.value("screenshots").toArray()) {
                    if (safeRelative(s.toString())) {
                        shots.append(repo.url + s.toString());
                    }
                }
                app.insert("screenshots", shots);
                // The exact source of this bundle (copyleft apps must offer it).
                const QString source = app.value("sourceArchive").toString();
                app.insert("sourceUrl", safeRelative(source) ? repo.url + source : QString());
                const auto rank = [&](const QJsonObject &a) {
                    return a.value("official").toBool() ? 2 : a.value("repo").toString() == installedFrom(id) ? 1 : 0;
                };
                const auto it = byId.constFind(id);
                if (it == byId.constEnd() || rank(app) > rank(*it)
                    || (rank(app) == rank(*it) && it->value("versionCode").toInt() < app.value("versionCode").toInt())) {
                    byId.insert(id, app);
                }
            }
        }
    }
    QJsonArray out;
    for (const QJsonObject &o : byId) {
        out.append(o);
    }
    return {{"apps", out}, {"featured", featured}, {"picks", picks}};
}

QJsonObject Repos::find(const QString &id)
{
    for (const QJsonValue &v : available().value("apps").toArray()) {
        if (v.toObject().value("id").toString() == id) {
            return v.toObject();
        }
    }
    return {};
}
