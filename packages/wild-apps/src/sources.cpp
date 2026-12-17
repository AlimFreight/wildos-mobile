#include "sources.h"

#include "common.h"
#include "repos.h"
#include "trust.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QUrl>

#include <algorithm>
#include <cstdio>

namespace {

const QString kSourceType = QStringLiteral("org.wildos.apps.repository");
const QString kDescription = QStringLiteral("wild-repo.json");

// The key id in groups of four, as tools/wild-app-repo prints it, so it is
// easy to read out against the publisher's copy.
QString fingerprint(const QString &keyId)
{
    QStringList groups;
    for (qsizetype i = 0; i < keyId.size(); i += 4) {
        groups << keyId.mid(i, 4);
    }
    return groups.join(' ');
}

QString plainKeyId(QString f)
{
    f.remove(' ').remove(':');
    return f.toLower();
}

bool userAdded(const Repo &r)
{
    return QFileInfo(r.source).canonicalPath() == QFileInfo(userReposDir()).canonicalFilePath();
}

bool validName(const QString &name)
{
    static const QRegularExpression re(QStringLiteral("^[a-z0-9][a-z0-9-]{1,39}$"));
    return re.match(name).hasMatch();
}

// Control and formatting characters (right-to-left overrides among them)
// could make one title read like another.
bool plainText(const QString &text)
{
    return std::none_of(text.begin(), text.end(), [](QChar c) {
        return c.category() == QChar::Other_Control || c.category() == QChar::Other_Format;
    });
}

QStringList installedFromRepo(const QString &name)
{
    QStringList ids;
    for (const QFileInfo &fi : QDir(Paths::appsRoot()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (installedFrom(fi.fileName()) == name) {
            ids << fi.fileName();
        }
    }
    return ids;
}

void print(const QJsonValue &v)
{
    const QByteArray out = v.isArray() ? QJsonDocument(v.toArray()).toJson(QJsonDocument::Indented)
                                       : QJsonDocument(v.toObject()).toJson(QJsonDocument::Indented);
    std::fwrite(out.constData(), 1, size_t(out.size()), stdout);
}

QJsonObject describe(const Repo &r)
{
    QJsonArray ids;
    QJsonArray prints;
    for (const QByteArray &root : r.roots) {
        const QString id = Trust::keyId(root);
        ids.append(id);
        prints.append(fingerprint(id));
    }
    QJsonObject o{{"name", r.name},
                  {"title", r.title},
                  {"url", r.url},
                  {"channel", r.channel},
                  {"mirrors", QJsonArray::fromStringList(r.mirrors)},
                  {"official", r.official},
                  {"userAdded", userAdded(r)},
                  {"keyIds", ids},
                  {"fingerprints", prints},
                  {"installed", QJsonArray::fromStringList(installedFromRepo(r.name))}};
    QJsonObject index;
    Trust::Cert cert;
    QString error;
    if (Repos::cachedIndex(r, &index, &cert, &error)) {
        o.insert("appCount", index.value("appCount").toInt());
        o.insert("updated", index.value("generated").toString());
    } else {
        o.insert("error", error);
    }
    return o;
}

int list()
{
    QList<Repo> repos = loadRepos();
    std::stable_sort(repos.begin(), repos.end(), [](const Repo &a, const Repo &b) {
        if (a.official != b.official) {
            return a.official;
        }
        return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
    });
    QJsonArray out;
    for (const Repo &r : repos) {
        out.append(describe(r));
    }
    if (jsonOutput()) {
        print(out);
        return 0;
    }
    for (const QJsonValue &v : out) {
        const QJsonObject o = v.toObject();
        const QString kind = o.value("official").toBool() ? QStringLiteral("official")
                             : o.value("userAdded").toBool() ? QStringLiteral("added on this phone")
                                                              : QStringLiteral("comes with this phone");
        const QString apps = o.contains("appCount") ? QStringLiteral("%1 apps").arg(o.value("appCount").toInt())
                                                    : o.value("error").toString();
        std::printf("%s (%s, %s)\n  %s, %s channel, %s\n", qPrintable(o.value("title").toString()),
                    qPrintable(o.value("name").toString()), qPrintable(kind), qPrintable(o.value("url").toString()),
                    qPrintable(o.value("channel").toString()), qPrintable(apps));
        for (const QJsonValue &f : o.value("fingerprints").toArray()) {
            std::printf("  root key %s\n", qPrintable(f.toString()));
        }
    }
    return 0;
}

QString normalise(const QString &address)
{
    QString a = address.trimmed();
    if (a.endsWith(kDescription)) {
        a.chop(kDescription.size());
    }
    if (a.startsWith('/')) {
        a = QUrl::fromLocalFile(a).toString();
    } else if (!a.contains("://")) {
        a.prepend("https://");
    }
    return a.endsWith('/') ? a : a + '/';
}

// Fetches a site's wild-repo.json, then checks its channel index against
// the root keys it names exactly as a refresh would. *info is what the
// Store shows before the person decides.
bool inspect(const QString &address, const QString &wantChannel, Repo *out, QJsonObject *info, QString *error)
{
    const QString url = normalise(address);
    const QUrl u(url);
    // The fingerprint only means something if the key came from the site
    // the person named, so plain http, where anyone on the way could swap
    // it, is refused. Mirrors may be plain http: everything fetched from
    // them is checked against the pinned key.
    if (!u.isValid() || (!u.isLocalFile() && (u.scheme() != u"https" || u.host().isEmpty()))) {
        *error = QStringLiteral("a source's address starts with https://");
        return false;
    }
    bool missing = false;
    QString fetchError;
    const QByteArray data = Repos::fetch(url + kDescription, &fetchError, {}, &missing);
    if (data.isEmpty()) {
        *error = missing ? QStringLiteral("there is no Wild OS app source at %1").arg(url)
                         : QStringLiteral("cannot reach %1: %2").arg(url, fetchError);
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &pe);
    const QJsonObject d = doc.object();
    if (data.size() > 64 * 1024 || pe.error != QJsonParseError::NoError || d.value("format").toInt() != 1
        || d.value("type").toString() != kSourceType) {
        *error = QStringLiteral("%1 is not a format 1 source description").arg(kDescription);
        return false;
    }

    Repo r;
    r.name = d.value("name").toString();
    r.title = d.value("title").toString().simplified();
    r.url = url;
    if (!validName(r.name)) {
        *error = QStringLiteral("the source's name must be 2 to 40 lower case letters, digits and dashes");
        return false;
    }
    if (r.title.isEmpty() || r.title.size() > 48 || !plainText(r.title)) {
        *error = QStringLiteral("the source needs a plain title of up to 48 characters");
        return false;
    }
    for (const QJsonValue &v : d.value("mirrors").toArray()) {
        const QString m = v.toString();
        const QUrl mu(m);
        if (mu.isValid() && !mu.host().isEmpty() && (mu.scheme() == u"https" || mu.scheme() == u"http")) {
            r.mirrors << (m.endsWith('/') ? m : m + '/');
        }
    }
    static const QRegularExpression channelRe(QStringLiteral("^[a-z]+$"));
    QStringList channels;
    for (const QJsonValue &v : d.value("channels").toArray()) {
        if (channelRe.match(v.toString()).hasMatch()) {
            channels << v.toString();
        }
    }
    r.channel = !wantChannel.isEmpty() ? wantChannel
                : channels.isEmpty() || channels.contains("stable") ? QStringLiteral("stable")
                                                                     : channels.first();
    if (!channelRe.match(r.channel).hasMatch() || (!channels.isEmpty() && !channels.contains(r.channel))) {
        *error = QStringLiteral("the source has no %1 channel").arg(r.channel);
        return false;
    }
    QJsonArray keyIds;
    QJsonArray prints;
    for (const QJsonValue &v : d.value("roots").toArray()) {
        const QByteArray pem = v.toString().toLatin1();
        const QString id = Trust::keyId(pem);
        if (id.isEmpty()) {
            *error = QStringLiteral("a root key in %1 is not an Ed25519 public key").arg(kDescription);
            return false;
        }
        r.roots << pem;
        keyIds.append(id);
        prints.append(fingerprint(id));
    }
    if (r.roots.isEmpty() || r.roots.size() > 4) {
        *error = QStringLiteral("%1 must name one to four root keys").arg(kDescription);
        return false;
    }

    // Nothing the person adds may pass for a source that came with the
    // phone, by name (it would replace that source's entry) or by title.
    bool already = false;
    QString squashed = r.title.toLower();
    squashed.remove(' ');
    for (const Repo &s : loadRepos()) {
        if (userAdded(s)) {
            already = already || s.name == r.name;
            continue;
        }
        if (s.name == r.name) {
            *error = QStringLiteral("the source calls itself %1, the name of a source that comes with this phone")
                         .arg(r.name);
            return false;
        }
        if (s.title.compare(r.title, Qt::CaseInsensitive) == 0) {
            *error = QStringLiteral("the source calls itself %1, like one that comes with this phone").arg(r.title);
            return false;
        }
    }
    if (squashed.startsWith("wildos")) {
        *error = QStringLiteral("only Wild OS's own sources can be called Wild OS");
        return false;
    }

    Trust::Cert cert;
    const QJsonObject body = Repos::probe(r, &cert, error);
    if (body.isEmpty()) {
        return false;
    }
    if (body.value("repository").toString() != r.name) {
        *error = QStringLiteral("the catalogue is signed for %1, not for %2")
                     .arg(body.value("repository").toString(), r.name);
        return false;
    }

    const QString description = d.value("description").toString().simplified();
    const QString homepage = d.value("homepage").toString();
    *info = {{"name", r.name},
             {"title", r.title},
             {"description", description.size() <= 300 && plainText(description) ? description : QString()},
             {"homepage", QUrl(homepage).scheme() == u"https" ? homepage : QString()},
             {"url", r.url},
             {"channel", r.channel},
             {"channels", QJsonArray::fromStringList(channels)},
             {"mirrors", QJsonArray::fromStringList(r.mirrors)},
             {"keyIds", keyIds},
             {"fingerprints", prints},
             {"appCount", body.value("appCount").toInt()},
             {"sequence", body.value("sequence")},
             {"updated", body.value("generated").toString()},
             {"signedBy", cert.keyId},
             {"alreadyAdded", already}};
    *out = r;
    return true;
}

// Removes a source the person added: its entry, the keys beside it and
// what was fetched from it.
void removeFiles(const QString &name)
{
    const QString dir = userReposDir();
    const QString conf = dir + "/" + name + ".conf";
    QStringList keys;
    {
        QSettings s(conf, QSettings::IniFormat);
        keys = s.value("Repo/Root").toString().split(',', Qt::SkipEmptyParts);
    }
    for (const QString &k : keys) {
        // Only key files beside the entry, where repo add puts them; an
        // entry written by hand may point at keys that are not ours.
        const QString file = k.trimmed();
        if (!file.contains('/') && file.endsWith(".pub")) {
            QFile::remove(dir + "/" + file);
        }
    }
    QFile::remove(conf);
    QDir(Paths::repoCache(name)).removeRecursively();
}

int add(const QString &address, const QString &channel, const QStringList &expected)
{
    Repo r;
    QJsonObject info;
    QString error;
    if (!inspect(address, channel, &r, &info, &error)) {
        fail(error);
    }
    if (info.value("alreadyAdded").toBool()) {
        fail(QStringLiteral("%1 is already on this phone").arg(r.title));
    }
    // The Store passes the fingerprints it showed, so a key swapped
    // between looking and adding is caught.
    if (!expected.isEmpty()) {
        QSet<QString> want;
        QSet<QString> have;
        for (const QString &e : expected) {
            want.insert(plainKeyId(e));
        }
        for (const QJsonValue &v : info.value("keyIds").toArray()) {
            have.insert(v.toString());
        }
        if (want != have) {
            fail(QStringLiteral("the source's root key is not the one you checked; check its fingerprint again"));
        }
    }

    const QString dir = userReposDir();
    QDir().mkpath(dir);
    QStringList keyFiles;
    for (qsizetype i = 0; i < r.roots.size(); i++) {
        const QString file = r.name + (i == 0 ? QString() : QStringLiteral("-%1").arg(i + 1)) + ".root.pub";
        QSaveFile f(dir + "/" + file);
        if (!f.open(QIODevice::WriteOnly) || f.write(r.roots.at(i)) != r.roots.at(i).size() || !f.commit()) {
            fail(QStringLiteral("cannot save the source's key"));
        }
        keyFiles << file;
    }
    // Written under another name and moved into place, so a refresh at the
    // same moment never reads half an entry.
    const QString conf = dir + "/" + r.name + ".conf";
    const QString pending = dir + "/." + r.name + ".conf.new";
    QFile::remove(pending);
    {
        QSettings s(pending, QSettings::IniFormat);
        s.beginGroup("Repo");
        s.setValue("Title", r.title);
        s.setValue("Url", r.url);
        if (!r.mirrors.isEmpty()) {
            s.setValue("Mirrors", r.mirrors.join(','));
        }
        s.setValue("Channel", r.channel);
        s.setValue("Root", keyFiles.join(','));
        s.endGroup();
        s.sync();
        if (s.status() != QSettings::NoError) {
            fail(QStringLiteral("cannot save the source"));
        }
    }
    // A cache left by an earlier source of the same name would hold its
    // sequence and key serials against this one.
    QDir(Paths::repoCache(r.name)).removeRecursively();
    if (!QFile::rename(pending, conf)) {
        QFile::remove(pending);
        fail(QStringLiteral("cannot save the source"));
    }

    QString refreshError = QStringLiteral("the saved entry could not be read back");
    for (const Repo &saved : loadRepos()) {
        if (saved.name == r.name && userAdded(saved)) {
            refreshError = Repos::refreshOne(saved);
        }
    }
    if (!refreshError.isEmpty()) {
        removeFiles(r.name);
        fail(QStringLiteral("cannot fetch the catalogue: %1").arg(refreshError));
    }
    emitEvent("done", {{"name", r.name}, {"title", r.title}, {"appCount", info.value("appCount")}});
    if (!jsonOutput()) {
        std::printf("added %s (%d apps), root key %s\n", qPrintable(r.title), info.value("appCount").toInt(),
                    qPrintable(info.value("fingerprints").toArray().first().toString()));
    }
    return 0;
}

int remove(const QString &name)
{
    if (name.isEmpty() || name.contains('/') || name.startsWith('.')) {
        fail(QStringLiteral("there is no source called %1 on this phone").arg(name));
    }
    if (!QFileInfo::exists(userReposDir() + "/" + name + ".conf")) {
        for (const Repo &r : loadRepos()) {
            if (r.name == name) {
                fail(QStringLiteral("%1 comes with this phone and cannot be removed").arg(r.title));
            }
        }
        fail(QStringLiteral("there is no source called %1 on this phone").arg(name));
    }
    // Apps from it stay, with their data: removing a source is not
    // removing what came from it. They get no more updates from it.
    const QStringList apps = installedFromRepo(name);
    removeFiles(name);
    emitEvent("done", {{"name", name}, {"installed", QJsonArray::fromStringList(apps)}});
    if (!jsonOutput()) {
        std::printf("removed %s\n", qPrintable(name));
        if (!apps.isEmpty()) {
            std::printf("these stay installed and get no more updates from it: %s\n", qPrintable(apps.join(", ")));
        }
    }
    return 0;
}

} // namespace

int Sources::run(const QStringList &args)
{
    const QString sub = args.value(0);
    QString channel;
    QStringList prints;
    QStringList rest;
    for (qsizetype i = 1; i < args.size(); i++) {
        if (args.at(i) == u"--channel" && i + 1 < args.size()) {
            channel = args.at(++i);
        } else if (args.at(i) == u"--fingerprint" && i + 1 < args.size()) {
            prints << args.at(++i);
        } else {
            rest << args.at(i);
        }
    }
    if (sub == u"list" && rest.isEmpty()) {
        return list();
    }
    if (sub == u"inspect" && rest.size() == 1) {
        Repo r;
        QJsonObject info;
        QString error;
        if (!inspect(rest.first(), channel, &r, &info, &error)) {
            fail(error);
        }
        if (jsonOutput()) {
            emitEvent("source", info);
            return 0;
        }
        std::printf("%s (%s)\n  %s, %s channel, %d apps\n", qPrintable(r.title), qPrintable(r.name),
                    qPrintable(r.url), qPrintable(r.channel), info.value("appCount").toInt());
        for (const QJsonValue &f : info.value("fingerprints").toArray()) {
            std::printf("  root key %s\n", qPrintable(f.toString()));
        }
        std::puts("Check the fingerprint against the one the publisher gave you before adding it.");
        return 0;
    }
    if (sub == u"add" && rest.size() == 1) {
        return add(rest.first(), channel, prints);
    }
    if (sub == u"remove" && rest.size() == 1) {
        return remove(rest.first());
    }
    std::fputs("usage: wild-apps [--json] repo list | inspect URL [--channel C] | add URL [--channel C] "
               "[--fingerprint F]... | remove NAME\n",
               stderr);
    return 2;
}
