#include "store.h"

#include "permissions.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkInformation>
#include <QUrl>

namespace {

QString fileUrl(const QString &path)
{
    return path.isEmpty() ? QString() : QUrl::fromLocalFile(path).toString();
}

// What the runtime says when it cannot reach a repository at all.
bool looksOffline(const QString &error)
{
    const QString e = error.toLower();
    return e.contains("host") || e.contains("connection") || e.contains("network") || e.contains("timed out")
           || e.contains("timeout") || e.contains("resolve");
}

} // namespace

Store::Store(QObject *parent)
    : QObject(parent)
{
    if (QNetworkInformation::loadBackendByFeatures(QNetworkInformation::Feature::Reachability)) {
        auto *info = QNetworkInformation::instance();
        auto apply = [this, info] {
            const auto r = info->reachability();
            setOnline(r == QNetworkInformation::Reachability::Online
                      || r == QNetworkInformation::Reachability::Unknown);
        };
        connect(info, &QNetworkInformation::reachabilityChanged, this, apply);
        apply();
    }
    // What was fetched before shows at once; then fetch what is new.
    loadCatalogue();
    loadInstalled();
    refresh();
}

Store::~Store()
{
    // Closing the Store stops a running job; the runtime only switches to a
    // new version once it is fully unpacked, so nothing is left half done.
    m_queue.clear();
    if (m_running) {
        m_running->kill();
        m_running->waitForFinished(2000);
    }
    if (m_refresher) {
        m_refresher->kill();
        m_refresher->waitForFinished(2000);
    }
}

void Store::bump()
{
    m_revision++;
    emit changed();
}

void Store::setOnline(bool online)
{
    if (m_online == online) {
        return;
    }
    m_online = online;
    bump();
    if (online && (m_status == "offline" || m_status == "error")) {
        refresh();
    }
}

QByteArray Store::runQuiet(const QStringList &args, bool *ok)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.start("wild-apps", args);
    const bool done = p.waitForFinished(30000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    if (ok) {
        *ok = done;
    }
    return p.readAllStandardOutput();
}

void Store::loadCatalogue()
{
    bool ok = false;
    const QJsonObject all = QJsonDocument::fromJson(runQuiet({"available"}, &ok)).object();
    QHash<QString, QJsonObject> catalog;
    for (const QJsonValue &v : all.value("apps").toArray()) {
        catalog.insert(v.toObject().value("id").toString(), v.toObject());
    }
    m_catalog = catalog;
    m_featured.clear();
    m_picks.clear();
    for (const QJsonValue &v : all.value("featured").toArray()) {
        m_featured << v.toString();
    }
    for (const QJsonValue &v : all.value("picks").toArray()) {
        m_picks << v.toString();
    }
    if (!m_catalog.isEmpty()) {
        m_status = "ready";
    } else if (!m_refreshing) {
        m_status = !m_online || looksOffline(m_message) ? "offline" : "error";
        if (m_status == "error" && m_message.isEmpty()) {
            m_message = QStringLiteral("No app repository is set up on this phone.");
        }
    }
    m_catalogRevision++;
    bump();
    emit listsChanged();
}

void Store::loadInstalled()
{
    QHash<QString, QJsonObject> installed;
    for (const QJsonValue &v : QJsonDocument::fromJson(runQuiet({"list"})).array()) {
        installed.insert(v.toObject().value("id").toString(), v.toObject());
    }
    m_installed = installed;
    m_updatesChecked = m_status == "ready" || !m_catalog.isEmpty();
    bump();
    emit listsChanged();
}

void Store::refresh()
{
    if (m_refresher) {
        return;
    }
    m_refreshing = true;
    if (m_status == "offline" || m_status == "error") {
        m_status = m_catalog.isEmpty() ? "loading" : "ready";
    }
    bump();
    m_refresher = new QProcess(this);
    connect(m_refresher, &QProcess::finished, this, [this](int code) {
        QString error;
        for (const QByteArray &line : m_refresher->readAllStandardOutput().split('\n')) {
            const QJsonObject o = QJsonDocument::fromJson(line).object();
            if (o.value("event").toString() == u"error" || o.value("event").toString() == u"warning") {
                error = o.value("message").toString();
            }
        }
        m_refresher->deleteLater();
        m_refresher = nullptr;
        m_refreshing = false;
        if (code == 0) {
            m_online = true;
            m_message.clear();
        } else {
            m_message = looksOffline(error) ? QStringLiteral("No connection. Check Wi-Fi or mobile data and try again.")
                                            : error;
            if (looksOffline(error)) {
                m_online = false;
            }
        }
        loadCatalogue();
        loadInstalled();
    });
    m_refresher->start("wild-apps", {"--json", "refresh"});
}

QVariantMap Store::describe(const QString &id) const
{
    const auto it = m_catalog.constFind(id);
    const bool inCatalog = it != m_catalog.constEnd();
    const QJsonObject inst = m_installed.value(id);
    if (!inCatalog && inst.isEmpty()) {
        return {};
    }
    // The catalogue entry when there is one; what is installed otherwise.
    const QJsonObject a = inCatalog ? *it : inst;
    const QJsonObject badges = a.value("badges").toObject();
    const bool official = a.value("official").toBool();
    const bool made = official && badges.value("madeForWildOS").toBool();
    const QString tested = badges.value("tested").toString();
    const bool source = official && badges.contains("source");
    const bool reproducible = source && badges.value("reproducible").toBool();

    QVariantMap m;
    m["id"] = id;
    m["name"] = a.value("name").toString(id.section('.', -1));
    m["summary"] = a.value("summary").toString();
    // The catalogue's categories for the app, when it gives any (Store board,
    // Categories); an empty list otherwise.
    m["categories"] = a.value("categories").toVariant().toStringList();
    m["description"] = a.value("description").toArray().toVariantList();
    m["developer"] = a.value("developer").toString();
    // A repository Wild OS runs signs for the developer it names.
    m["verified"] = official;
    m["license"] = a.value("license").toString();
    m["sourceUrl"] = a.value("sourceUrl").toString();
    m["sourceSize"] = a.value("sourceSize").toDouble();
    m["icon"] = fileUrl(inCatalog ? a.value("iconPath").toString() : inst.value("iconPath").toString());
    QVariantList shots;
    for (const QJsonValue &s : a.value("screenshots").toArray()) {
        shots << QVariantMap{{"thumb", s.toString()}, {"full", s.toString()}, {"width", 0}, {"height", 0}};
    }
    m["screenshots"] = shots;
    m["remote"] = a.value("repo").toString();
    m["remoteTitle"] = a.value("repoTitle").toString(QStringLiteral("this phone"));
    // Every platform app is built against the phone's own platform.
    m["phoneReady"] = true;
    m["madeForWildOS"] = made;
    m["tested"] = !tested.isEmpty();
    m["testedOn"] = tested;
    m["source"] = source;
    m["reproducible"] = reproducible;
    m["inCatalog"] = inCatalog;

    QString badge;
    if (made) {
        badge = "Made for Wild OS";
    } else if (!tested.isEmpty()) {
        badge = "Tested on Wild OS";
    } else if (source) {
        badge = "Built from source";
    } else if (official) {
        badge = "Verified developer";
    }
    m["badge"] = badge;
    m["badgeKind"] = "trust";

    const bool installed = !inst.isEmpty();
    m["installed"] = installed;
    m["launchable"] = installed;
    m["hasUpdate"] = installed && inCatalog
                     && a.value("versionCode").toInt() > inst.value("versionCode").toInt();
    m["version"] = installed ? inst.value("version").toString() : a.value("version").toString();
    m["newVersion"] = a.value("version").toString();
    const QVariantMap job = m_jobs.value(id).toMap();
    m["job"] = job.value("kind").toString();
    m["progress"] = job.value("progress", -1.0);
    m["queued"] = job.value("queued", false);
    m["error"] = m_errors.value(id);

    m["detailsLoaded"] = true;
    m["detailsPending"] = false;
    m["detailsError"] = QString();
    m["downloadSize"] = a.value("downloadSize").toDouble();
    m["installedSize"] = installed ? inst.value("installedSize").toDouble() : a.value("installedSize").toDouble();
    m["dataSize"] = inst.value("dataSize").toDouble();
    m["permissions"] = Permissions::describe(a.value("permissions").toArray(), a.value("uses").toObject());
    return m;
}

QVariantMap Store::app(const QString &id) const
{
    return describe(id);
}

QVariantMap Store::featured() const
{
    QStringList candidates = m_featured;
    candidates << m_picks;
    for (const QString &id : std::as_const(candidates)) {
        if (!m_catalog.contains(id)) {
            continue;
        }
        QVariantMap m = describe(id);
        // The card's chip: the strongest mark the app has really earned.
        m["mark"] = m.value("madeForWildOS").toBool() ? "Made for Wild OS"
                    : m.value("tested").toBool()      ? "Tested on Wild OS"
                    : m.value("source").toBool()      ? "Built from source"
                                                      : "Made for phones";
        return m;
    }
    return {};
}

QStringList Store::picks() const
{
    QStringList out;
    const QString featuredId = featured().value("id").toString();
    for (const QString &id : m_picks) {
        if (id != featuredId && m_catalog.contains(id)) {
            out << id;
        }
    }
    return out;
}

QStringList Store::browse() const
{
    QStringList ids = m_catalog.keys();
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(ids.begin(), ids.end(), [&](const QString &x, const QString &y) {
        const auto px = m_picks.indexOf(x);
        const auto py = m_picks.indexOf(y);
        if ((px >= 0) != (py >= 0)) {
            return px >= 0;
        }
        if (px >= 0) {
            return px < py;
        }
        return collator.compare(m_catalog.value(x).value("name").toString(),
                                m_catalog.value(y).value("name").toString()) < 0;
    });
    return ids;
}

QStringList Store::search(const QString &query) const
{
    const QStringList words = query.toLower().split(' ', Qt::SkipEmptyParts);
    if (words.isEmpty()) {
        return {};
    }
    QList<QPair<int, QString>> hits;
    for (auto it = m_catalog.constBegin(); it != m_catalog.constEnd(); ++it) {
        const QString name = it->value("name").toString().toLower();
        const QString summary = it->value("summary").toString().toLower();
        const QString description = QJsonDocument(it->value("description").toArray()).toJson().toLower();
        int score = 0;
        bool all = true;
        for (const QString &w : words) {
            const int s = name.startsWith(w) ? 40 : name.contains(w) ? 25 : summary.contains(w) ? 8
                        : description.contains(w.toUtf8()) ? 4 : it.key().toLower().contains(w) ? 2 : 0;
            if (s == 0) {
                all = false;
                break;
            }
            score += s;
        }
        if (all) {
            hits << qMakePair(score, it.key());
        }
    }
    std::sort(hits.begin(), hits.end(), [this](const auto &x, const auto &y) {
        return x.first != y.first ? x.first > y.first
                                  : m_catalog.value(x.second).value("name").toString()
                                        < m_catalog.value(y.second).value("name").toString();
    });
    QStringList out;
    for (const auto &h : hits) {
        out << h.second;
    }
    return out;
}

QStringList Store::sortedByName(const QStringList &ids) const
{
    QList<QPair<QString, QString>> named;
    for (const QString &id : ids) {
        named << qMakePair(describe(id).value("name").toString(), id);
    }
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(named.begin(), named.end(), [&](const auto &a, const auto &b) {
        return collator.compare(a.first, b.first) < 0;
    });
    QStringList out;
    for (const auto &n : named) {
        out << n.second;
    }
    return out;
}

QStringList Store::updates() const
{
    QStringList ids;
    for (auto it = m_installed.constBegin(); it != m_installed.constEnd(); ++it) {
        const auto c = m_catalog.constFind(it.key());
        if (c != m_catalog.constEnd() && c->value("versionCode").toInt() > it->value("versionCode").toInt()) {
            ids << it.key();
        }
    }
    return sortedByName(ids);
}

QStringList Store::installed() const
{
    return sortedByName(m_installed.keys());
}

void Store::enqueue(const Job &job)
{
    if (m_jobs.contains(job.id)) {
        return;
    }
    m_errors.remove(job.id);
    m_jobs.insert(job.id, QVariantMap{{"kind", job.kind}, {"progress", -1.0}, {"queued", true}});
    m_queue.append(job);
    bump();
    startNext();
}

void Store::startNext()
{
    if (m_running || m_queue.isEmpty()) {
        return;
    }
    m_current = m_queue.takeFirst();
    QVariantMap j = m_jobs.value(m_current.id).toMap();
    j["queued"] = false;
    m_jobs.insert(m_current.id, j);
    bump();

    m_running = new QProcess(this);
    connect(m_running, &QProcess::readyReadStandardOutput, this, [this] {
        while (m_running->canReadLine()) {
            const QJsonObject o = QJsonDocument::fromJson(m_running->readLine()).object();
            if (o.value("event").toString() == u"progress") {
                QVariantMap j = m_jobs.value(m_current.id).toMap();
                j["progress"] = o.value("fraction").toDouble();
                m_jobs.insert(m_current.id, j);
                bump();
            } else if (o.value("event").toString() == u"error") {
                m_running->setProperty("error", o.value("message").toString());
            }
        }
    });
    connect(m_running, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_running->readAllStandardOutput();
        const QString error = m_running->property("error").toString();
        const bool killed = m_running->property("cancelled").toBool();
        m_running->deleteLater();
        m_running = nullptr;
        if (killed) {
            finishJob(false, QString());
        } else {
            finishJob(status == QProcess::NormalExit && code == 0,
                      error.isEmpty() ? QStringLiteral("Something went wrong.") : error);
        }
    });
    const QString verb = m_current.kind == u"uninstall" ? "remove" : m_current.kind;
    m_running->start("wild-apps", {"--json", verb, m_current.id});
}

void Store::finishJob(bool ok, const QString &error)
{
    const Job job = m_current;
    m_jobs.remove(job.id);
    if (!ok && !error.isEmpty()) {
        const QString shown = looksOffline(error) ? QStringLiteral("No connection. Check Wi-Fi or mobile data and try again.")
                                                  : error.left(1).toUpper() + error.mid(1) + ".";
        m_errors.insert(job.key, shown);
        emit failed(job.key, shown);
    }
    if (job.key == u"all") {
        QVariantMap all = m_jobs.value("all").toMap();
        const int total = all.value("total").toInt();
        const int done = all.value("done").toInt() + 1;
        all["done"] = done;
        all["progress"] = total > 0 ? double(done) / total : 1.0;
        all["queued"] = false;
        if (done >= total) {
            m_jobs.remove("all");
        } else {
            m_jobs.insert("all", all);
        }
    }
    loadInstalled();
    startNext();
}

void Store::install(const QString &id)
{
    if (m_catalog.contains(id) && !m_installed.contains(id)) {
        enqueue({id, "install", id});
    }
}

void Store::update(const QString &id)
{
    if (m_installed.contains(id)) {
        enqueue({id, "update", id});
    }
}

void Store::uninstall(const QString &id)
{
    if (m_installed.contains(id)) {
        enqueue({id, "uninstall", id});
    }
}

void Store::updateAll()
{
    const QStringList ids = updates();
    if (ids.isEmpty() || m_jobs.contains("all")) {
        return;
    }
    m_errors.remove("all");
    m_jobs.insert("all", QVariantMap{{"kind", "update-all"}, {"progress", 0.0}, {"queued", false},
                                     {"total", int(ids.size())}, {"done", 0}});
    for (const QString &id : ids) {
        enqueue({id, "update", "all"});
    }
}

void Store::cancel(const QString &id)
{
    for (int i = 0; i < m_queue.size(); i++) {
        if (m_queue.at(i).id == id) {
            m_queue.removeAt(i);
            m_jobs.remove(id);
            bump();
            return;
        }
    }
    if (m_running && m_current.id == id && m_current.kind != u"uninstall") {
        m_running->setProperty("cancelled", true);
        m_running->kill();
    }
}

void Store::clearError(const QString &id)
{
    if (m_errors.remove(id)) {
        bump();
    }
}

void Store::open(const QString &id)
{
    // In its own app-wild-ID-N.scope, as the shell starts apps (D57), so
    // wildos-perfd treats it as itself and not as part of the Store.
    QProcess::startDetached("wild-apps", {"launch", id});
}
