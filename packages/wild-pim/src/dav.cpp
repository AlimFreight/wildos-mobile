#include "dav.h"

#include "db.h"
#include "secrets.h"
#include "xml.h"

#include <QCryptographicHash>
#include <QEventLoop>
#include <QHash>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>
#include <QUrl>

namespace
{

const QByteArray kPropfindPrincipal =
    "<d:propfind xmlns:d=\"DAV:\"><d:prop><d:current-user-principal/></d:prop></d:propfind>";
const QByteArray kPropfindHomes =
    "<d:propfind xmlns:d=\"DAV:\" xmlns:card=\"urn:ietf:params:xml:ns:carddav\" "
    "xmlns:cal=\"urn:ietf:params:xml:ns:caldav\"><d:prop><d:displayname/><d:resourcetype/>"
    "<card:addressbook-home-set/><cal:calendar-home-set/></d:prop></d:propfind>";
const QByteArray kPropfindCollections =
    "<d:propfind xmlns:d=\"DAV:\" xmlns:cal=\"urn:ietf:params:xml:ns:caldav\" "
    "xmlns:ical=\"http://apple.com/ns/ical/\" xmlns:cs=\"http://calendarserver.org/ns/\"><d:prop>"
    "<d:resourcetype/><d:displayname/><ical:calendar-color/><cal:supported-calendar-component-set/>"
    "<d:current-user-privilege-set/><cs:getctag/><d:sync-token/></d:prop></d:propfind>";
const QByteArray kPropfindEtags =
    "<d:propfind xmlns:d=\"DAV:\"><d:prop><d:resourcetype/><d:getetag/></d:prop></d:propfind>";

QString colourOf(const QString &c)
{
    // Apple writes #RRGGBBAA.
    if (c.startsWith(u'#') && c.size() == 9) {
        return c.left(7);
    }
    return c.startsWith(u'#') && c.size() == 7 ? c : QStringLiteral("#7cb8ff");
}

QString idFor(const QString &account, const QString &href)
{
    return account + u':' + QString::fromLatin1(QCryptographicHash::hash(href.toUtf8(), QCryptographicHash::Sha1).toHex().left(12));
}

QString xmlEscape(const QString &s)
{
    return s.toHtmlEscaped();
}

}

Sync::Sync(QObject *parent) : QObject(parent) {}

QString Sync::absolute(const QString &href) const
{
    return QUrl(m_base).resolved(QUrl(href)).toString();
}

Sync::Reply Sync::request(const QByteArray &verb, const QString &urlIn, const QByteArray &body,
                          const QList<QPair<QByteArray, QByteArray>> &headers)
{
    if (!m_nam) {
        m_nam = new QNetworkAccessManager(this);
        // No cookies and no cache: each request stands on its own.
        m_nam->setCookieJar(nullptr);
    }
    Reply out;
    QString url = urlIn;
    for (int hop = 0; hop < 5; ++hop) {
        QNetworkRequest req{QUrl(url)};
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
        req.setTransferTimeout(30000);
        req.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("WildOS-PIM/0.1"));
        req.setRawHeader("Authorization", "Basic " + (m_user + u':' + m_password).toUtf8().toBase64());
        if (!body.isEmpty()) {
            req.setHeader(QNetworkRequest::ContentTypeHeader, QByteArray("application/xml; charset=utf-8"));
        }
        for (const auto &[k, v] : headers) {
            req.setRawHeader(k, v);
        }
        QNetworkReply *reply = m_nam->sendCustomRequest(req, verb, body);
        QEventLoop loop;
        connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        out.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        out.body = reply->readAll();
        out.etag = reply->rawHeader("ETag");
        if (out.status == 0) {
            out.error = reply->errorString();
        }
        const QByteArray location = reply->rawHeader("Location");
        reply->deleteLater();
        if ((out.status == 301 || out.status == 302 || out.status == 307 || out.status == 308) && !location.isEmpty()) {
            const QUrl next = QUrl(url).resolved(QUrl(QString::fromUtf8(location)));
            // Never follow a redirect from HTTPS down to plain HTTP with the
            // password on it.
            if (QUrl(url).scheme() == u"https" && next.scheme() != u"https") {
                out.error = QStringLiteral("The server redirected to an insecure address.");
                return out;
            }
            url = next.toString();
            if (hop == 0 && urlIn == m_base) {
                m_base = url;
            }
            continue;
        }
        return out;
    }
    return out;
}

QVariantList Sync::listCollections(const QString &home, const QString &account, bool contacts)
{
    QVariantList out;
    const Reply r = request("PROPFIND", absolute(home), kPropfindCollections, {{"Depth", "1"}});
    if (r.status != 207) {
        return out;
    }
    for (const dav::Response &resp : dav::parseMultistatus(r.body)) {
        const bool book = resp.types.contains("addressbook");
        const bool cal = resp.types.contains("calendar")
                         && (resp.components.isEmpty() || resp.components.contains("VEVENT"));
        if ((contacts && !book) || (!contacts && !cal)) {
            continue;
        }
        const bool writable = resp.privileges.isEmpty() || resp.privileges.contains("write")
                              || resp.privileges.contains("all") || resp.privileges.contains("write-content");
        QString name = resp.props.value("displayname");
        if (name.isEmpty()) {
            name = QUrl(absolute(resp.href)).fileName(QUrl::FullyDecoded);
            if (name.isEmpty()) {
                const QStringList parts = resp.href.split(u'/', Qt::SkipEmptyParts);
                name = parts.isEmpty() ? QStringLiteral("Calendar") : parts.last();
            }
        }
        out << QVariantMap{{"id", idFor(account, resp.href)}, {"account", account}, {"href", resp.href},
                           {"name", name}, {"color", colourOf(resp.props.value("calendar-color"))},
                           {"readOnly", !writable}};
    }
    return out;
}

bool Sync::discover(const QString &urlIn, QString *principal, QVariantList *books, QVariantList *calendars,
                    QString *error)
{
    QString url = urlIn.trimmed();
    if (!url.contains(QLatin1String("://"))) {
        url = QStringLiteral("https://") + url;
    }
    const QUrl parsed(url);
    if (!parsed.isValid() || parsed.host().isEmpty()) {
        *error = QStringLiteral("That address is not a web address.");
        return false;
    }
    QStringList candidates{url};
    if (parsed.path().isEmpty() || parsed.path() == u"/") {
        candidates << parsed.resolved(QUrl("/.well-known/carddav")).toString()
                   << parsed.resolved(QUrl("/.well-known/caldav")).toString();
    }
    QStringList homesBooks, homesCals;
    bool reached = false, unauthorised = false;
    for (const QString &c : std::as_const(candidates)) {
        m_base = c;
        Reply r = request("PROPFIND", c, kPropfindPrincipal, {{"Depth", "0"}});
        if (r.status == 401 || r.status == 403) {
            unauthorised = true;
            continue;
        }
        if (r.status != 207) {
            if (r.status == 0 && error->isEmpty()) {
                *error = r.error;
            }
            continue;
        }
        reached = true;
        QString p;
        for (const dav::Response &resp : dav::parseMultistatus(r.body)) {
            if (!resp.hrefs.value("current-user-principal").isEmpty()) {
                p = resp.hrefs.value("current-user-principal").first();
            }
        }
        const QString target = p.isEmpty() ? m_base : absolute(p);
        r = request("PROPFIND", target, kPropfindHomes, {{"Depth", "0"}});
        if (r.status != 207) {
            continue;
        }
        for (const dav::Response &resp : dav::parseMultistatus(r.body)) {
            homesBooks << resp.hrefs.value("addressbook-home-set");
            homesCals << resp.hrefs.value("calendar-home-set");
            // The address may itself be one address book or calendar.
            if (resp.types.contains("addressbook") || resp.types.contains("calendar")) {
                const QString parent = QUrl(target).resolved(QUrl("..")).path();
                (resp.types.contains("addressbook") ? homesBooks : homesCals) << parent;
            }
        }
        if (!p.isEmpty()) {
            *principal = absolute(p);
        }
        if (!homesBooks.isEmpty() || !homesCals.isEmpty()) {
            break;
        }
    }
    if (!reached) {
        if (unauthorised) {
            *error = QStringLiteral("The server did not accept that user name and password.");
        } else if (error->isEmpty()) {
            *error = QStringLiteral("No CardDAV or CalDAV server answered at that address.");
        }
        return false;
    }
    homesBooks.removeDuplicates();
    homesCals.removeDuplicates();
    for (const QString &h : std::as_const(homesBooks)) {
        *books << listCollections(h, QString(), true);
    }
    for (const QString &h : std::as_const(homesCals)) {
        *calendars << listCollections(h, QString(), false);
    }
    if (books->isEmpty() && calendars->isEmpty()) {
        *error = QStringLiteral("The server answered, but has no address books or calendars for this account.");
        return false;
    }
    return true;
}

void Sync::addAccount(const QString &token, const QString &url, const QString &user, const QString &password)
{
    m_user = user;
    m_password = password;
    QString principal, error;
    QVariantList books, calendars;
    if (!discover(url, &principal, &books, &calendars, &error)) {
        emit failed(token, error);
        return;
    }
    const QString host = QUrl(m_base).host();
    const QString id = Db::saveAccount({{"title", user + u'@' + host}, {"url", m_base}, {"user", user},
                                        {"principal", principal}});
    if (!secrets::store(id, QStringLiteral("%1 on %2 (Contacts and Calendar)").arg(user, host), password)) {
        Db::removeAccount(id);
        emit failed(token, QStringLiteral("The password could not be kept in the keyring. Unlock the phone and try again."));
        return;
    }
    for (QVariant v : std::as_const(books)) {
        QVariantMap b = v.toMap();
        b["account"] = id;
        b["id"] = idFor(id, b.value("href").toString());
        Db::saveCollection("contacts", b);
    }
    for (QVariant v : std::as_const(calendars)) {
        QVariantMap c = v.toMap();
        c["account"] = id;
        c["id"] = idFor(id, c.value("href").toString());
        Db::saveCollection("events", c);
    }
    emit added(token, id);
    syncAccount(id);
}

void Sync::syncAll()
{
    for (const QVariant &a : Db::accounts()) {
        syncAccount(a.toMap().value("id").toString());
    }
}

void Sync::syncAccount(const QString &id)
{
    const QVariantMap a = Db::account(id);
    if (a.isEmpty()) {
        return;
    }
    m_base = a.value("url").toString();
    m_user = a.value("user").toString();
    m_password = secrets::lookup(id);
    if (m_password.isEmpty()) {
        Db::setAccountState(id, "locked", QStringLiteral("Waiting for the keyring. Unlock the phone."));
        emit finished(id, false);
        return;
    }
    Db::setAccountState(id, "syncing", {});

    // Collections added or removed on the server since the last sync.
    QString principal = a.value("principal").toString();
    if (!principal.isEmpty()) {
        const Reply r = request("PROPFIND", principal, kPropfindHomes, {{"Depth", "0"}});
        if (r.status == 401 || r.status == 403) {
            Db::setAccountState(id, "auth", QStringLiteral("The server no longer accepts the password."));
            m_password.fill(u'\0');
            emit finished(id, false);
            return;
        }
        if (r.status == 207) {
            for (const dav::Response &resp : dav::parseMultistatus(r.body)) {
                for (const bool contacts : {true, false}) {
                    const QStringList homes = resp.hrefs.value(contacts ? "addressbook-home-set" : "calendar-home-set");
                    if (homes.isEmpty()) {
                        continue;
                    }
                    const QString kind = contacts ? QStringLiteral("contacts") : QStringLiteral("events");
                    QSet<QString> seen;
                    for (const QString &h : homes) {
                        for (QVariant v : listCollections(h, id, contacts)) {
                            QVariantMap c = v.toMap();
                            c["id"] = idFor(id, c.value("href").toString());
                            seen.insert(c.value("id").toString());
                            Db::saveCollection(kind, c);
                        }
                    }
                    for (const QVariant &c : Db::collections(kind, id)) {
                        if (!seen.contains(c.toMap().value("id").toString())) {
                            Db::removeCollection(kind, c.toMap().value("id").toString());
                        }
                    }
                }
            }
        }
    }

    bool ok = true;
    QString error;
    for (const char *kind : {"contacts", "events"}) {
        for (const QVariant &c : Db::collections(kind, id)) {
            ok = syncCollection(kind, c.toMap(), &error) && ok;
        }
    }
    m_password.fill(u'\0');
    m_password.clear();
    Db::setAccountState(id, ok ? "ok" : "error", ok ? QString() : error);
    emit finished(id, ok);
}

bool Sync::syncCollection(const QString &kind, const QVariantMap &collection, QString *error)
{
    const bool contacts = kind == u"contacts";
    const QString colId = collection.value("id").toString();
    const QString colUrl = absolute(collection.value("href").toString());
    const QByteArray mime = contacts ? "text/vcard; charset=utf-8" : "text/calendar; charset=utf-8";

    // Up: what changed here.
    if (!collection.value("readOnly").toBool()) {
        for (const Db::Item &item : Db::items(kind, colId)) {
            if (!item.dirty) {
                continue;
            }
            if (item.deleted) {
                if (!item.href.isEmpty()) {
                    const Reply r = request("DELETE", absolute(item.href), {},
                                            item.etag.isEmpty() ? QList<QPair<QByteArray, QByteArray>>{}
                                                                : QList<QPair<QByteArray, QByteArray>>{{"If-Match", item.etag.toUtf8()}});
                    if (r.status >= 400 && r.status != 404 && r.status != 412) {
                        *error = QStringLiteral("Could not delete on the server (%1).").arg(r.status);
                        continue;
                    }
                }
                Db::markClean(kind, item.id, {}, {});
                continue;
            }
            QString href = item.href;
            QList<QPair<QByteArray, QByteArray>> headers{{"Content-Type", mime}};
            if (href.isEmpty()) {
                QString name = item.id;
                name.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]")), QStringLiteral("_"));
                href = QUrl(colUrl.endsWith(u'/') ? colUrl : colUrl + u'/').resolved(QUrl(name + (contacts ? ".vcf" : ".ics"))).path();
                headers << qMakePair(QByteArray("If-None-Match"), QByteArray("*"));
            } else if (!item.etag.isEmpty()) {
                headers << qMakePair(QByteArray("If-Match"), item.etag.toUtf8());
            }
            const QByteArray data = Db::serverData(kind, item.id).toUtf8();
            const Reply r = request("PUT", absolute(href), data, headers);
            if (r.status == 412) {
                // Changed on the server since: the server's version comes
                // down below and wins.
                continue;
            }
            if (r.status < 200 || r.status >= 300) {
                *error = QStringLiteral("The server refused a change (%1).").arg(r.status ? QString::number(r.status) : r.error);
                continue;
            }
            Db::markClean(kind, item.id, href, QString::fromUtf8(r.etag));
        }
    }

    // Down: what the server has.
    const Reply list = request("PROPFIND", colUrl, kPropfindEtags, {{"Depth", "1"}});
    if (list.status == 401 || list.status == 403) {
        *error = QStringLiteral("The server no longer accepts the password.");
        return false;
    }
    if (list.status != 207) {
        *error = list.status ? QStringLiteral("The server answered %1.").arg(list.status) : list.error;
        return false;
    }
    QHash<QString, QString> server; // path -> etag
    const QString colPath = QUrl(colUrl).path();
    for (const dav::Response &resp : dav::parseMultistatus(list.body)) {
        const QString path = QUrl(absolute(resp.href)).path();
        if (resp.types.contains("collection") || path == colPath || path + u'/' == colPath) {
            continue;
        }
        server.insert(path, resp.props.value("getetag"));
    }
    QStringList fetch;
    QSet<QString> known;
    for (const Db::Item &item : Db::items(kind, colId)) {
        if (item.href.isEmpty()) {
            continue;
        }
        const QString path = QUrl(absolute(item.href)).path();
        known.insert(path);
        if (!server.contains(path)) {
            if (!item.dirty || item.deleted) {
                Db::removeFromServer(kind, item.id);
            }
        } else if (server.value(path) != item.etag) {
            fetch << path;
        }
    }
    for (auto it = server.cbegin(); it != server.cend(); ++it) {
        if (!known.contains(it.key())) {
            fetch << it.key();
        }
    }
    // In batches through multiget; one by one if the server has no multiget.
    const QByteArray dataProp = contacts ? "<card:address-data/>" : "<cal:calendar-data/>";
    for (int i = 0; i < fetch.size(); i += 40) {
        QByteArray body = contacts ? "<card:addressbook-multiget xmlns:d=\"DAV:\" xmlns:card=\"urn:ietf:params:xml:ns:carddav\">"
                                   : "<cal:calendar-multiget xmlns:d=\"DAV:\" xmlns:cal=\"urn:ietf:params:xml:ns:caldav\">";
        body += "<d:prop><d:getetag/>" + dataProp + "</d:prop>";
        const QStringList batch = fetch.mid(i, 40);
        for (const QString &h : batch) {
            body += "<d:href>" + xmlEscape(QString::fromUtf8(QUrl::toPercentEncoding(h, "/@:"))).toUtf8() + "</d:href>";
        }
        body += contacts ? "</card:addressbook-multiget>" : "</cal:calendar-multiget>";
        const Reply r = request("REPORT", colUrl, body, {{"Depth", "1"}});
        QSet<QString> got;
        if (r.status == 207) {
            for (const dav::Response &resp : dav::parseMultistatus(r.body)) {
                const QString data = resp.props.value(contacts ? "address-data" : "calendar-data");
                if (data.isEmpty()) {
                    continue;
                }
                const QString path = QUrl(absolute(resp.href)).path();
                Db::putFromServer(kind, colId, path, resp.props.value("getetag"), data);
                got.insert(path);
            }
        }
        for (const QString &h : batch) {
            if (got.contains(h)) {
                continue;
            }
            const Reply g = request("GET", absolute(h));
            if (g.status == 200) {
                Db::putFromServer(kind, colId, h, QString::fromUtf8(g.etag), QString::fromUtf8(g.body));
            }
        }
    }
    return error->isEmpty();
}

