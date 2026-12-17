#include "db.h"

#include "ical.h"
#include "numbers.h"
#include "vcard.h"

#include <QCollator>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QThread>
#include <QUuid>

#include <climits>

namespace Db
{

namespace
{

QString s_dir;
QMutex s_lock;
const int kSchema = 1;

QString uuid()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

qint64 now()
{
    return QDateTime::currentMSecsSinceEpoch();
}

QSqlQuery exec(const QString &sql, const QVariantList &args = {})
{
    QSqlQuery q(conn());
    q.prepare(sql);
    for (const QVariant &a : args) {
        q.addBindValue(a);
    }
    if (!q.exec()) {
        qWarning("wild-pim: %s: %s", qPrintable(sql.left(60)), qPrintable(q.lastError().text()));
    }
    return q;
}

QVariant scalar(const QString &sql, const QVariantList &args = {})
{
    QSqlQuery q = exec(sql, args);
    return q.next() ? q.value(0) : QVariant();
}

QString toJson(const QVariantMap &m)
{
    return QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(m)).toJson(QJsonDocument::Compact));
}

QVariantMap fromJson(const QString &s)
{
    return QJsonDocument::fromJson(s.toUtf8()).object().toVariantMap();
}

QString initialOf(const QString &name)
{
    for (const QChar c : name) {
        if (c.isLetter()) {
            // Fold accents so "Émile" files under E.
            const QString d = QString(c).normalized(QString::NormalizationForm_D);
            return d.left(1).toUpper();
        }
        if (c.isDigit() || !c.isSpace()) {
            return QStringLiteral("#");
        }
    }
    return QStringLiteral("#");
}

QString accountOf(const QString &kind, const QString &collection)
{
    return scalar(kind == u"contacts" ? QStringLiteral("SELECT account FROM books WHERE id = ?")
                                      : QStringLiteral("SELECT account FROM calendars WHERE id = ?"),
                  {collection})
        .toString();
}

bool isRemote(const QString &kind, const QString &collection)
{
    return !accountOf(kind, collection).isEmpty();
}

QString photoPath(const QString &id, const QByteArray &bytes)
{
    const bool png = bytes.startsWith("\x89PNG");
    return dataDir() + "/photos/" + id + (png ? ".png" : ".jpg");
}

void writePhoto(const QString &id, const QByteArray &bytes, QVariantMap *stored)
{
    for (const char *ext : {".png", ".jpg"}) {
        QFile::remove(dataDir() + "/photos/" + id + ext);
    }
    if (bytes.isEmpty()) {
        stored->remove("photo");
        return;
    }
    const QString path = photoPath(id, bytes);
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(bytes);
        stored->insert("photo", path);
    }
}

void indexNumbers(const QString &id, const QVariantMap &c)
{
    exec("DELETE FROM numbers WHERE contact = ?", {id});
    for (const QVariant &v : c.value("numbers").toList()) {
        const QVariantMap n = v.toMap();
        const QString key = numbers::key(n.value("value").toString());
        if (!key.isEmpty()) {
            exec("INSERT INTO numbers (contact, key, value, label) VALUES (?, ?, ?, ?)",
                 {id, key, n.value("value"), n.value("label")});
        }
    }
}

// Only the fields people edit; anything else in the map is ignored.
const QStringList kContactFields = {"name", "given", "family", "prefix", "suffix", "nickname", "org", "title", "note",
                                    "birthday", "numbers", "emails", "addresses", "groups", "starred"};

QVariantMap rowToContact(QSqlQuery &q)
{
    QVariantMap c = fromJson(q.value("data").toString());
    c["id"] = q.value("id");
    c["book"] = q.value("book");
    c["starred"] = q.value("starred").toBool();
    c["self"] = q.value("self").toBool();
    c["name"] = q.value("name");
    const QString photo = q.value("photo").toString();
    c["photo"] = QFile::exists(photo) ? photo : QString();
    c["initial"] = initialOf(q.value("name").toString());
    return c;
}

void storeContact(const QString &id, const QString &book, QVariantMap data, const QString &vcardText,
                  const QString &href, const QString &etag, bool dirty, bool self, const QByteArray *photoBytes)
{
    data.remove("id");
    data.remove("photo");
    data.remove("photoData");
    data.remove("removePhoto");
    data.remove("book");
    data.remove("self");
    data.remove("initial");
    data["uid"] = data.value("uid").toString().isEmpty() ? id : data.value("uid");
    const QString name = vcard::displayName(data);
    data["name"] = name;
    QVariantMap stored;
    QString photo = scalar("SELECT photo FROM contacts WHERE id = ?", {id}).toString();
    if (photoBytes) {
        writePhoto(id, *photoBytes, &stored);
        photo = stored.value("photo").toString();
    }
    exec("INSERT INTO contacts (id, book, name, sort, starred, self, data, vcard, photo, href, etag, dirty, deleted, modified) "
         "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 0, ?) "
         "ON CONFLICT(id) DO UPDATE SET book = excluded.book, name = excluded.name, sort = excluded.sort, "
         "starred = excluded.starred, self = excluded.self, data = excluded.data, "
         "vcard = COALESCE(excluded.vcard, contacts.vcard), photo = excluded.photo, "
         "href = COALESCE(excluded.href, contacts.href), etag = COALESCE(excluded.etag, contacts.etag), "
         "dirty = excluded.dirty, deleted = 0, modified = excluded.modified",
         {id, book, name, name.toLower(), data.value("starred").toBool() ? 1 : 0, self ? 1 : 0, toJson(data),
          vcardText.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(vcardText), photo,
          href.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(href),
          etag.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(etag), dirty ? 1 : 0, now()});
    indexNumbers(id, data);
}

// A remote item moved or deleted leaves a tombstone so the sync can delete
// it on the server.
void tombstone(const QString &kind, const QString &id)
{
    const bool contacts = kind == u"contacts";
    const QString table = contacts ? QStringLiteral("contacts") : QStringLiteral("events");
    const QString col = contacts ? QStringLiteral("book") : QStringLiteral("calendar");
    QSqlQuery q = exec(QStringLiteral("SELECT %1, href, etag FROM %2 WHERE id = ?").arg(col, table), {id});
    if (!q.next() || q.value(1).toString().isEmpty()) {
        return;
    }
    const QString collection = q.value(0).toString();
    exec(QStringLiteral("INSERT OR REPLACE INTO %1 (id, %2, href, etag, dirty, deleted, modified) VALUES (?, ?, ?, ?, 1, 1, ?)")
             .arg(table, col),
         {"deleted:" + uuid(), collection, q.value(1), q.value(2), now()});
    emit notifier()->dirty(accountOf(kind, collection));
}

QByteArray photoBytesOf(const QVariant &v)
{
    if (v.typeId() == QMetaType::QByteArray) {
        return v.toByteArray();
    }
    QString s = v.toString();
    const int comma = s.indexOf(u',');
    if (s.startsWith(QLatin1String("data:")) && comma > 0) {
        s = s.mid(comma + 1);
    }
    return QByteArray::fromBase64(s.toLatin1());
}

void updateEventRow(const QString &id, const QString &calendar, const QString &text, const QString &href,
                    const QString &etag, bool dirty)
{
    qint64 start, end, lastEnd;
    bool recurring;
    ical::bounds(text, &start, &end, &lastEnd, &recurring);
    const QVariantMap e = ical::read(text);
    exec("INSERT INTO events (id, calendar, ical, title, start, end, lastEnd, recurring, href, etag, dirty, deleted, modified) "
         "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 0, ?) "
         "ON CONFLICT(id) DO UPDATE SET calendar = excluded.calendar, ical = excluded.ical, title = excluded.title, "
         "start = excluded.start, end = excluded.end, lastEnd = excluded.lastEnd, recurring = excluded.recurring, "
         "href = COALESCE(excluded.href, events.href), etag = COALESCE(excluded.etag, events.etag), "
         "dirty = excluded.dirty, deleted = 0, modified = excluded.modified",
         {id, calendar, text, e.value("title"), start, end, lastEnd, recurring ? 1 : 0,
          href.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(href),
          etag.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(etag), dirty ? 1 : 0, now()});
}

QVariantMap calendarRow(const QString &id)
{
    QSqlQuery q = exec("SELECT name, color, readonly, account, visible FROM calendars WHERE id = ?", {id});
    if (!q.next()) {
        return {};
    }
    return {{"id", id}, {"name", q.value(0)}, {"color", q.value(1)}, {"readOnly", q.value(2).toBool()},
            {"account", q.value(3)}, {"visible", q.value(4).toBool()}};
}

} // namespace

Notifier *notifier()
{
    static Notifier *n = new Notifier;
    return n;
}

QString dataDir()
{
    return s_dir;
}

QSqlDatabase conn()
{
    const QString name = QStringLiteral("pim-%1").arg(quintptr(QThread::currentThreadId()));
    if (QSqlDatabase::contains(name)) {
        return QSqlDatabase::database(name);
    }
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", name);
    db.setDatabaseName(s_dir + "/pim.db");
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=5000");
    db.open();
    QSqlQuery(db).exec("PRAGMA journal_mode=WAL");
    QSqlQuery(db).exec("PRAGMA foreign_keys=ON");
    return db;
}

bool open(const QString &dir)
{
    QMutexLocker lock(&s_lock);
    s_dir = dir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/wildos/pim" : dir;
    QDir().mkpath(s_dir + "/photos");
    QFile::setPermissions(s_dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QSqlDatabase db = conn();
    if (!db.isOpen()) {
        return false;
    }
    QFile::setPermissions(s_dir + "/pim.db", QFile::ReadOwner | QFile::WriteOwner);
    const int version = scalar("PRAGMA user_version").toInt();
    if (version < 1) {
        const char *schema[] = {
            "CREATE TABLE IF NOT EXISTS contacts (id TEXT PRIMARY KEY, book TEXT NOT NULL DEFAULT 'local', "
            "name TEXT, sort TEXT, starred INTEGER NOT NULL DEFAULT 0, self INTEGER NOT NULL DEFAULT 0, data TEXT, "
            "vcard TEXT, photo TEXT, href TEXT, etag TEXT, dirty INTEGER NOT NULL DEFAULT 0, "
            "deleted INTEGER NOT NULL DEFAULT 0, modified INTEGER)",
            "CREATE TABLE IF NOT EXISTS numbers (contact TEXT NOT NULL, key TEXT NOT NULL, value TEXT, label TEXT)",
            "CREATE INDEX IF NOT EXISTS numbers_key ON numbers (key)",
            "CREATE INDEX IF NOT EXISTS numbers_contact ON numbers (contact)",
            "CREATE TABLE IF NOT EXISTS books (id TEXT PRIMARY KEY, account TEXT NOT NULL DEFAULT '', href TEXT, "
            "name TEXT, token TEXT, readonly INTEGER NOT NULL DEFAULT 0)",
            "CREATE TABLE IF NOT EXISTS calendars (id TEXT PRIMARY KEY, account TEXT NOT NULL DEFAULT '', href TEXT, "
            "name TEXT, color TEXT, token TEXT, readonly INTEGER NOT NULL DEFAULT 0, visible INTEGER NOT NULL DEFAULT 1)",
            "CREATE TABLE IF NOT EXISTS events (id TEXT PRIMARY KEY, calendar TEXT NOT NULL, ical TEXT, title TEXT, "
            "start INTEGER, end INTEGER, lastEnd INTEGER, recurring INTEGER NOT NULL DEFAULT 0, href TEXT, etag TEXT, "
            "dirty INTEGER NOT NULL DEFAULT 0, deleted INTEGER NOT NULL DEFAULT 0, modified INTEGER)",
            "CREATE INDEX IF NOT EXISTS events_range ON events (start, lastEnd)",
            "CREATE TABLE IF NOT EXISTS accounts (id TEXT PRIMARY KEY, title TEXT, url TEXT, user TEXT, principal TEXT, "
            "state TEXT, message TEXT, lastSync INTEGER)",
            "CREATE TABLE IF NOT EXISTS fired (key TEXT PRIMARY KEY, at INTEGER)",
            "INSERT OR IGNORE INTO books (id, name) VALUES ('local', 'This phone')",
            "INSERT OR IGNORE INTO calendars (id, name, color) VALUES ('local', 'Calendar', '#7cb8ff')",
        };
        for (const char *s : schema) {
            exec(QString::fromLatin1(s));
        }
        exec(QStringLiteral("PRAGMA user_version = %1").arg(kSchema));
    }
    // Reminders that fired over a week ago can never fire again.
    exec("DELETE FROM fired WHERE at < ?", {now() - 8 * 24 * 3600 * 1000LL});
    return true;
}

QVariantList contacts(const QVariantMap &query)
{
    const QString search = query.value("search").toString().trimmed();
    const bool starredOnly = query.value("starred").toBool();
    const QString group = query.value("group").toString();
    const int limit = query.value("limit", -1).toInt();
    const QString searchDigits = numbers::digits(search).remove(u'+');
    QSet<QString> byNumber;
    if (searchDigits.size() >= 3) {
        QSqlQuery q = exec("SELECT contact, value FROM numbers");
        while (q.next()) {
            if (numbers::digits(q.value(1).toString()).contains(searchDigits)) {
                byNumber.insert(q.value(0).toString());
            }
        }
    }
    QVariantList out;
    QSqlQuery q = exec("SELECT * FROM contacts WHERE deleted = 0 AND self = 0");
    while (q.next()) {
        QVariantMap c = rowToContact(q);
        if (starredOnly && !c.value("starred").toBool()) {
            continue;
        }
        if (!group.isEmpty() && !c.value("groups").toStringList().contains(group)) {
            continue;
        }
        if (!search.isEmpty()) {
            const QString hay = c.value("name").toString() + u' ' + c.value("org").toString() + u' '
                                + c.value("nickname").toString();
            bool hit = hay.contains(search, Qt::CaseInsensitive) || byNumber.contains(c.value("id").toString());
            for (const QVariant &e : c.value("emails").toList()) {
                hit = hit || e.toMap().value("value").toString().contains(search, Qt::CaseInsensitive);
            }
            if (!hit) {
                continue;
            }
        }
        const QVariantList nums = c.value("numbers").toList();
        c["number"] = nums.isEmpty() ? QString() : nums.first().toMap().value("value").toString();
        out << c;
    }
    QCollator coll;
    coll.setCaseSensitivity(Qt::CaseInsensitive);
    coll.setIgnorePunctuation(true);
    std::sort(out.begin(), out.end(), [&](const QVariant &a, const QVariant &b) {
        const QString ia = a.toMap().value("initial").toString(), ib = b.toMap().value("initial").toString();
        // Names that start with a digit or symbol go after Z, as on Android.
        if ((ia == u"#") != (ib == u"#")) {
            return ib == u"#";
        }
        return coll.compare(a.toMap().value("name").toString(), b.toMap().value("name").toString()) < 0;
    });
    if (limit >= 0 && out.size() > limit) {
        out = out.mid(0, limit);
    }
    return out;
}

QVariantMap contact(const QString &id)
{
    QSqlQuery q = exec("SELECT * FROM contacts WHERE id = ? AND deleted = 0", {id});
    if (!q.next()) {
        return {};
    }
    QVariantMap c = rowToContact(q);
    c["readOnly"] = scalar("SELECT readonly FROM books WHERE id = ?", {c.value("book")}).toBool();
    return c;
}

QString saveContact(const QVariantMap &in)
{
    QString id = in.value("id").toString();
    QVariantMap data;
    QString book = in.value("book").toString();
    QString vcardText;
    QSqlQuery q = exec("SELECT data, book, vcard, self FROM contacts WHERE id = ? AND deleted = 0", {id});
    const bool exists = !id.isEmpty() && q.next();
    bool self = in.value("self").toBool();
    if (exists) {
        data = fromJson(q.value(0).toString());
        if (book.isEmpty()) {
            book = q.value(1).toString();
        }
        vcardText = q.value(2).toString();
        self = self || q.value(3).toBool();
        if (book != q.value(1).toString()) {
            // Moving between address books: delete there, create here.
            if (isRemote("contacts", q.value(1).toString())) {
                tombstone("contacts", id);
            }
            exec("UPDATE contacts SET href = NULL, etag = NULL WHERE id = ?", {id});
        }
    } else if (id.isEmpty()) {
        id = uuid();
    }
    if (self) {
        book = QStringLiteral("local");
    }
    if (book.isEmpty()) {
        book = defaultBook();
    }
    for (const QString &k : kContactFields) {
        if (in.contains(k)) {
            data[k] = in.value(k);
        }
    }
    if (in.contains("name") && (in.contains("given") || in.contains("family"))) {
        // The name follows the parts the person typed.
        data.remove("name");
    }
    QByteArray photo;
    const QByteArray *photoPtr = nullptr;
    if (in.value("removePhoto").toBool()) {
        photoPtr = &photo;
    } else if (in.contains("photoData")) {
        photo = photoBytesOf(in.value("photoData"));
        photoPtr = &photo;
    }
    const bool remote = isRemote("contacts", book);
    storeContact(id, book, data, vcardText, {}, {}, remote, self, photoPtr);
    emit notifier()->contactsChanged({id});
    if (remote) {
        emit notifier()->dirty(accountOf("contacts", book));
    }
    return id;
}

void deleteContacts(const QStringList &ids)
{
    for (const QString &id : ids) {
        const QString book = scalar("SELECT book FROM contacts WHERE id = ?", {id}).toString();
        if (isRemote("contacts", book) && !scalar("SELECT href FROM contacts WHERE id = ?", {id}).toString().isEmpty()) {
            tombstone("contacts", id);
        }
        exec("DELETE FROM contacts WHERE id = ?", {id});
        exec("DELETE FROM numbers WHERE contact = ?", {id});
        for (const char *ext : {".png", ".jpg"}) {
            QFile::remove(dataDir() + "/photos/" + id + ext);
        }
    }
    emit notifier()->contactsChanged(ids);
}

void setStarred(const QString &id, bool starred)
{
    const QVariantMap c = contact(id);
    if (c.isEmpty() || c.value("starred").toBool() == starred) {
        return;
    }
    saveContact({{"id", id}, {"starred", starred}});
}

QVariantMap lookupNumber(const QString &number)
{
    const QString key = numbers::key(number);
    if (key.size() < 3) {
        return {};
    }
    QSqlQuery q = exec("SELECT n.contact, n.label, n.value FROM numbers n JOIN contacts c ON c.id = n.contact "
                       "WHERE n.key = ? AND c.deleted = 0 ORDER BY c.self, c.starred DESC LIMIT 1",
                       {key});
    if (!q.next()) {
        return {};
    }
    const QVariantMap c = contact(q.value(0).toString());
    return {{"id", c.value("id")}, {"name", c.value("name")}, {"label", q.value(1)}, {"number", q.value(2)},
            {"starred", c.value("starred")}, {"photo", c.value("photo")}, {"initial", c.value("initial")}};
}

QStringList starredKeys()
{
    QStringList out;
    QSqlQuery q = exec("SELECT DISTINCT n.key FROM numbers n JOIN contacts c ON c.id = n.contact "
                       "WHERE c.starred = 1 AND c.deleted = 0");
    while (q.next()) {
        out << q.value(0).toString();
    }
    return out;
}

QVariantList favourites(int limit)
{
    QVariantList out;
    for (const QVariant &v : contacts({{"starred", true}})) {
        const QVariantMap c = v.toMap();
        out << QVariantMap{{"id", c.value("id")}, {"name", c.value("name")}, {"initial", c.value("initial")},
                           {"number", c.value("number")}, {"photo", c.value("photo")}};
        if (limit > 0 && out.size() >= limit) {
            break;
        }
    }
    return out;
}

QStringList groups()
{
    QStringList out;
    QSqlQuery q = exec("SELECT data FROM contacts WHERE deleted = 0");
    while (q.next()) {
        for (const QString &g : fromJson(q.value(0).toString()).value("groups").toStringList()) {
            if (!out.contains(g)) {
                out << g;
            }
        }
    }
    QCollator coll;
    std::sort(out.begin(), out.end(), [&](const QString &a, const QString &b) { return coll.compare(a, b) < 0; });
    return out;
}

QVariantMap ownCard()
{
    QSqlQuery q = exec("SELECT id FROM contacts WHERE self = 1 AND deleted = 0 LIMIT 1");
    return q.next() ? contact(q.value(0).toString()) : QVariantMap();
}

void saveOwnCard(const QVariantMap &card)
{
    QVariantMap c = card;
    const QVariantMap existing = ownCard();
    c["id"] = existing.isEmpty() ? QStringLiteral("self") : existing.value("id").toString();
    c["self"] = true;
    saveContact(c);
}

QStringList importVCards(const QString &text, const QString &bookIn)
{
    const QString book = bookIn.isEmpty() ? defaultBook() : bookIn;
    const bool remote = isRemote("contacts", book);
    QStringList ids;
    for (const QString &card : vcard::split(text)) {
        QByteArray photo;
        QVariantMap c = vcard::parse(card, &photo);
        if (vcard::displayName(c).isEmpty() && c.value("numbers").toList().isEmpty()) {
            continue;
        }
        QString id = c.value("uid").toString();
        if (id.isEmpty()) {
            // Old phones write cards without a UID; one made from the name
            // and numbers still finds the same person on a second import.
            QStringList nums;
            for (const QVariant &n : c.value("numbers").toList()) {
                nums << numbers::key(n.toMap().value("value").toString());
            }
            id = QStringLiteral("vcf-") + QString::fromLatin1(QCryptographicHash::hash(
                (vcard::displayName(c) + u'|' + nums.join(u',')).toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
        }
        // Importing the same file again updates those contacts rather than
        // doubling them; a UID used in another address book gets a new id.
        const QString otherBook = scalar("SELECT book FROM contacts WHERE id = ? AND deleted = 0", {id}).toString();
        if ((!otherBook.isEmpty() && otherBook != book) || id == u"self") {
            id = uuid();
            c["uid"] = id;
        }
        storeContact(id, book, c, remote ? QString() : card, {}, {}, remote, false, photo.isEmpty() ? nullptr : &photo);
        ids << id;
    }
    if (!ids.isEmpty()) {
        emit notifier()->contactsChanged(ids);
        if (remote) {
            emit notifier()->dirty(accountOf("contacts", book));
        }
    }
    return ids;
}

QByteArray photo(const QString &id)
{
    const QString path = scalar("SELECT photo FROM contacts WHERE id = ?", {id}).toString();
    if (path.isEmpty()) {
        return {};
    }
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QString exportVCards(const QStringList &ids)
{
    QString out;
    for (const QString &id : ids) {
        out += serverData("contacts", id);
    }
    return out;
}

QVariantList books()
{
    QVariantList out;
    QSqlQuery q = exec("SELECT b.id, b.name, b.readonly, b.account, a.title FROM books b "
                       "LEFT JOIN accounts a ON a.id = b.account ORDER BY b.account, b.name");
    while (q.next()) {
        out << QVariantMap{{"id", q.value(0)}, {"name", q.value(1)}, {"readOnly", q.value(2).toBool()},
                           {"account", q.value(3)}, {"accountTitle", q.value(4)}};
    }
    return out;
}

QVariantList calendars()
{
    QVariantList out;
    QSqlQuery q = exec("SELECT c.id, c.name, c.color, c.readonly, c.account, c.visible, a.title FROM calendars c "
                       "LEFT JOIN accounts a ON a.id = c.account ORDER BY c.account, c.name");
    while (q.next()) {
        out << QVariantMap{{"id", q.value(0)}, {"name", q.value(1)}, {"color", q.value(2)},
                           {"readOnly", q.value(3).toBool()}, {"account", q.value(4)}, {"visible", q.value(5).toBool()},
                           {"accountTitle", q.value(6)}};
    }
    return out;
}

QString saveCalendar(const QVariantMap &c)
{
    QString id = c.value("id").toString();
    if (id.isEmpty()) {
        id = uuid();
        exec("INSERT INTO calendars (id, name, color) VALUES (?, ?, ?)",
             {id, c.value("name", "Calendar"), c.value("color", "#7cb8ff")});
    } else {
        if (c.contains("name")) exec("UPDATE calendars SET name = ? WHERE id = ?", {c.value("name"), id});
        if (c.contains("color")) exec("UPDATE calendars SET color = ? WHERE id = ?", {c.value("color"), id});
        if (c.contains("visible")) exec("UPDATE calendars SET visible = ? WHERE id = ?", {c.value("visible").toBool() ? 1 : 0, id});
    }
    emit notifier()->calendarsChanged();
    return id;
}

void deleteCalendar(const QString &id)
{
    if (id == u"local" || isRemote("events", id)) {
        return;
    }
    exec("DELETE FROM events WHERE calendar = ?", {id});
    exec("DELETE FROM calendars WHERE id = ?", {id});
    emit notifier()->calendarsChanged();
    emit notifier()->eventsChanged({});
}

QString defaultCalendar()
{
    // The first writable calendar of an account, else the phone's own.
    const QVariant v = scalar("SELECT id FROM calendars WHERE account != '' AND readonly = 0 ORDER BY account, name LIMIT 1");
    return v.isValid() ? v.toString() : QStringLiteral("local");
}

QString defaultBook()
{
    const QVariant v = scalar("SELECT id FROM books WHERE account != '' AND readonly = 0 ORDER BY account, name LIMIT 1");
    return v.isValid() ? v.toString() : QStringLiteral("local");
}

QVariantList occurrences(qint64 from, qint64 to)
{
    QHash<QString, QVariantMap> cals;
    for (const QVariant &v : calendars()) {
        cals.insert(v.toMap().value("id").toString(), v.toMap());
    }
    QList<QVariantMap> rows;
    QSqlQuery q = exec("SELECT id, calendar, ical FROM events WHERE deleted = 0 AND start < ? AND lastEnd >= ?", {to, from});
    while (q.next()) {
        const QVariantMap cal = cals.value(q.value(1).toString());
        if (cal.isEmpty() || !cal.value("visible").toBool()) {
            continue;
        }
        for (const ical::Occurrence &o : ical::expand(q.value(2).toString(), from, to)) {
            rows << QVariantMap{{"id", q.value(0)}, {"calendar", q.value(1)}, {"color", cal.value("color")},
                                {"title", o.title}, {"location", o.location}, {"start", o.start}, {"end", o.end},
                                {"original", o.original}, {"allDay", o.allDay}, {"recurring", o.recurring},
                                {"hasReminders", !o.alarms.isEmpty()}};
        }
    }
    std::sort(rows.begin(), rows.end(), [](const QVariantMap &a, const QVariantMap &b) {
        if (a.value("allDay").toBool() != b.value("allDay").toBool()) {
            return a.value("allDay").toBool();
        }
        return a.value("start").toLongLong() < b.value("start").toLongLong();
    });
    QVariantList out;
    for (const QVariantMap &m : rows) {
        out << m;
    }
    return out;
}

QVariantMap event(const QString &id)
{
    QSqlQuery q = exec("SELECT calendar, ical FROM events WHERE id = ? AND deleted = 0", {id});
    if (!q.next()) {
        return {};
    }
    QVariantMap e = ical::read(q.value(1).toString());
    const QVariantMap cal = calendarRow(q.value(0).toString());
    e["id"] = id;
    e["calendar"] = q.value(0);
    e["calendarName"] = cal.value("name");
    e["color"] = cal.value("color");
    e["readOnly"] = cal.value("readOnly");
    return e;
}

QString saveEvent(const QVariantMap &in)
{
    QString id = in.value("id").toString();
    QString calendar = in.value("calendar").toString();
    QString text;
    QSqlQuery q = exec("SELECT calendar, ical FROM events WHERE id = ? AND deleted = 0", {id});
    if (!id.isEmpty() && q.next()) {
        text = q.value(1).toString();
        const QString was = q.value(0).toString();
        if (calendar.isEmpty()) {
            calendar = was;
        } else if (calendar != was) {
            if (isRemote("events", was)) {
                tombstone("events", id);
            }
            exec("UPDATE events SET href = NULL, etag = NULL WHERE id = ?", {id});
        }
    }
    if (calendar.isEmpty()) {
        calendar = defaultCalendar();
    }
    if (calendarRow(calendar).value("readOnly").toBool()) {
        return {};
    }
    QVariantMap e = in;
    if (id.isEmpty()) {
        id = ical::newUid();
    }
    e["uid"] = id.startsWith(u"deleted:") ? ical::newUid() : id;
    text = ical::write(text, e);
    const bool remote = isRemote("events", calendar);
    updateEventRow(id, calendar, text, {}, {}, remote);
    emit notifier()->eventsChanged({id});
    if (remote) {
        emit notifier()->dirty(accountOf("events", calendar));
    }
    return id;
}

void deleteEvent(const QString &id, qint64 originalStart)
{
    QSqlQuery q = exec("SELECT calendar, ical, recurring, href FROM events WHERE id = ? AND deleted = 0", {id});
    if (!q.next()) {
        return;
    }
    const QString calendar = q.value(0).toString();
    const bool remote = isRemote("events", calendar);
    if (originalStart > 0 && q.value(2).toBool()) {
        updateEventRow(id, calendar, ical::exclude(q.value(1).toString(), originalStart), {}, {}, remote);
        if (remote) {
            emit notifier()->dirty(accountOf("events", calendar));
        }
    } else {
        if (remote && !q.value(3).toString().isEmpty()) {
            tombstone("events", id);
        }
        exec("DELETE FROM events WHERE id = ?", {id});
    }
    emit notifier()->eventsChanged({id});
}

QStringList importICalendar(const QString &text, const QString &calendarIn, QString *method)
{
    QString calendar = calendarIn.isEmpty() ? defaultCalendar() : calendarIn;
    if (calendarRow(calendar).value("readOnly").toBool()) {
        calendar = QStringLiteral("local");
    }
    const bool remote = isRemote("events", calendar);
    QStringList ids;
    for (const ical::Object &o : ical::split(text, method)) {
        QString id = o.uid;
        const QString there = scalar("SELECT calendar FROM events WHERE id = ? AND deleted = 0", {id}).toString();
        if (!there.isEmpty() && there != calendar) {
            // An updated invitation for an event already on the phone
            // replaces it where it is.
            if (calendarRow(there).value("readOnly").toBool()) {
                continue;
            }
            updateEventRow(id, there, o.text, {}, {}, isRemote("events", there));
        } else {
            updateEventRow(id, calendar, o.text, {}, {}, remote);
        }
        ids << id;
    }
    if (!ids.isEmpty()) {
        emit notifier()->eventsChanged(ids);
        if (remote) {
            emit notifier()->dirty(accountOf("events", calendar));
        }
    }
    return ids;
}

QString exportICalendar(const QStringList &ids)
{
    QStringList objects;
    for (const QString &id : ids) {
        const QString t = scalar("SELECT ical FROM events WHERE id = ? AND deleted = 0", {id}).toString();
        if (!t.isEmpty()) {
            objects << t;
        }
    }
    return ical::join(objects);
}

QVariantMap nextEvent(qint64 from, qint64 within)
{
    QVariantMap allDay;
    for (const QVariant &v : occurrences(from, from + within)) {
        const QVariantMap o = v.toMap();
        if (o.value("allDay").toBool()) {
            if (allDay.isEmpty() && o.value("start").toLongLong() <= from + 24 * 3600 * 1000LL) {
                allDay = o;
            }
            continue;
        }
        if (o.value("start").toLongLong() >= from) {
            return o;
        }
    }
    return allDay;
}

QVariantList dueReminders(qint64 from, qint64 to)
{
    QVariantList out;
    // Reminders are at most eight days before the event they belong to.
    const qint64 lead = 8 * 24 * 3600 * 1000LL;
    QSqlQuery q = exec("SELECT e.id, e.ical, c.visible FROM events e JOIN calendars c ON c.id = e.calendar "
                       "WHERE e.deleted = 0 AND e.start < ? AND e.lastEnd >= ?",
                       {to + lead, from});
    while (q.next()) {
        for (const ical::Occurrence &o : ical::expand(q.value(1).toString(), from, to + lead)) {
            for (int i = 0; i < o.alarms.size(); ++i) {
                const qint64 at = o.alarms.at(i);
                if (at >= from && at < to) {
                    out << QVariantMap{{"id", q.value(0)}, {"title", o.title}, {"location", o.location},
                                       {"start", o.start}, {"end", o.end}, {"allDay", o.allDay}, {"at", at},
                                       {"key", QStringLiteral("%1|%2|%3").arg(q.value(0).toString()).arg(o.original).arg(i)}};
                }
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("at").toLongLong() < b.toMap().value("at").toLongLong();
    });
    return out;
}

bool markFired(const QString &key)
{
    QSqlQuery q = exec("INSERT OR IGNORE INTO fired (key, at) VALUES (?, ?)", {key, now()});
    return q.numRowsAffected() > 0;
}

QVariantList accounts()
{
    QVariantList out;
    QSqlQuery q = exec("SELECT id, title, url, user, state, message, lastSync FROM accounts ORDER BY title");
    while (q.next()) {
        out << QVariantMap{{"id", q.value(0)}, {"title", q.value(1)}, {"url", q.value(2)}, {"user", q.value(3)},
                           {"state", q.value(4)}, {"message", q.value(5)}, {"lastSync", q.value(6).toLongLong()},
                           {"books", scalar("SELECT COUNT(*) FROM books WHERE account = ?", {q.value(0)}).toInt()},
                           {"calendars", scalar("SELECT COUNT(*) FROM calendars WHERE account = ?", {q.value(0)}).toInt()}};
    }
    return out;
}

QVariantMap account(const QString &id)
{
    QSqlQuery q = exec("SELECT id, title, url, user, principal, state FROM accounts WHERE id = ?", {id});
    if (!q.next()) {
        return {};
    }
    return {{"id", q.value(0)}, {"title", q.value(1)}, {"url", q.value(2)}, {"user", q.value(3)},
            {"principal", q.value(4)}, {"state", q.value(5)}};
}

QString saveAccount(const QVariantMap &a)
{
    QString id = a.value("id").toString();
    if (id.isEmpty()) {
        id = uuid();
    }
    exec("INSERT INTO accounts (id, title, url, user, principal, state) VALUES (?, ?, ?, ?, ?, 'new') "
         "ON CONFLICT(id) DO UPDATE SET title = excluded.title, url = excluded.url, user = excluded.user, "
         "principal = excluded.principal",
         {id, a.value("title"), a.value("url"), a.value("user"), a.value("principal")});
    emit notifier()->accountsChanged();
    return id;
}

void removeAccount(const QString &id)
{
    QStringList contactIds;
    QSqlQuery q = exec("SELECT c.id FROM contacts c JOIN books b ON b.id = c.book WHERE b.account = ?", {id});
    while (q.next()) {
        contactIds << q.value(0).toString();
    }
    for (const QString &c : std::as_const(contactIds)) {
        exec("DELETE FROM numbers WHERE contact = ?", {c});
        for (const char *ext : {".png", ".jpg"}) {
            QFile::remove(dataDir() + "/photos/" + c + ext);
        }
    }
    exec("DELETE FROM contacts WHERE book IN (SELECT id FROM books WHERE account = ?)", {id});
    exec("DELETE FROM events WHERE calendar IN (SELECT id FROM calendars WHERE account = ?)", {id});
    exec("DELETE FROM books WHERE account = ?", {id});
    exec("DELETE FROM calendars WHERE account = ?", {id});
    exec("DELETE FROM accounts WHERE id = ?", {id});
    emit notifier()->accountsChanged();
    emit notifier()->calendarsChanged();
    emit notifier()->contactsChanged(contactIds);
    emit notifier()->eventsChanged({});
}

void setAccountState(const QString &id, const QString &state, const QString &message)
{
    exec("UPDATE accounts SET state = ?, message = ? WHERE id = ?", {state, message, id});
    if (state == u"ok") {
        exec("UPDATE accounts SET lastSync = ? WHERE id = ?", {now(), id});
    }
    emit notifier()->accountsChanged();
}

void saveCollection(const QString &kind, const QVariantMap &c)
{
    if (kind == u"contacts") {
        exec("INSERT INTO books (id, account, href, name, readonly) VALUES (?, ?, ?, ?, ?) "
             "ON CONFLICT(id) DO UPDATE SET name = excluded.name, readonly = excluded.readonly",
             {c.value("id"), c.value("account"), c.value("href"), c.value("name"), c.value("readOnly").toBool() ? 1 : 0});
    } else {
        exec("INSERT INTO calendars (id, account, href, name, color, readonly) VALUES (?, ?, ?, ?, ?, ?) "
             "ON CONFLICT(id) DO UPDATE SET name = excluded.name, color = excluded.color, readonly = excluded.readonly",
             {c.value("id"), c.value("account"), c.value("href"), c.value("name"), c.value("color"),
              c.value("readOnly").toBool() ? 1 : 0});
        emit notifier()->calendarsChanged();
    }
}

QVariantList collections(const QString &kind, const QString &acct)
{
    QVariantList out;
    QSqlQuery q = exec(kind == u"contacts" ? QStringLiteral("SELECT id, href, token, readonly FROM books WHERE account = ?")
                                           : QStringLiteral("SELECT id, href, token, readonly FROM calendars WHERE account = ?"),
                       {acct});
    while (q.next()) {
        out << QVariantMap{{"id", q.value(0)}, {"href", q.value(1)}, {"token", q.value(2)}, {"readOnly", q.value(3).toBool()}};
    }
    return out;
}

void removeCollection(const QString &kind, const QString &id)
{
    if (kind == u"contacts") {
        QStringList ids;
        QSqlQuery q = exec("SELECT id FROM contacts WHERE book = ?", {id});
        while (q.next()) {
            ids << q.value(0).toString();
        }
        for (const QString &c : std::as_const(ids)) {
            exec("DELETE FROM numbers WHERE contact = ?", {c});
        }
        exec("DELETE FROM contacts WHERE book = ?", {id});
        exec("DELETE FROM books WHERE id = ?", {id});
        emit notifier()->contactsChanged(ids);
    } else {
        exec("DELETE FROM events WHERE calendar = ?", {id});
        exec("DELETE FROM calendars WHERE id = ?", {id});
        emit notifier()->calendarsChanged();
        emit notifier()->eventsChanged({});
    }
}

void setCollectionToken(const QString &kind, const QString &id, const QString &token)
{
    exec(kind == u"contacts" ? QStringLiteral("UPDATE books SET token = ? WHERE id = ?")
                             : QStringLiteral("UPDATE calendars SET token = ? WHERE id = ?"),
         {token, id});
}

QList<Item> items(const QString &kind, const QString &collection)
{
    QList<Item> out;
    QSqlQuery q = exec(kind == u"contacts"
                           ? QStringLiteral("SELECT id, href, etag, dirty, deleted FROM contacts WHERE book = ?")
                           : QStringLiteral("SELECT id, href, etag, dirty, deleted FROM events WHERE calendar = ?"),
                       {collection});
    while (q.next()) {
        Item i;
        i.id = q.value(0).toString();
        i.href = q.value(1).toString();
        i.etag = q.value(2).toString();
        i.dirty = q.value(3).toBool();
        i.deleted = q.value(4).toBool();
        out << i;
    }
    return out;
}

QString putFromServer(const QString &kind, const QString &collection, const QString &href, const QString &etag,
                      const QString &data)
{
    if (kind == u"contacts") {
        QByteArray photo;
        QVariantMap c = vcard::parse(data, &photo);
        QString id = scalar("SELECT id FROM contacts WHERE book = ? AND href = ?", {collection, href}).toString();
        if (id.isEmpty()) {
            id = c.value("uid").toString();
            if (id.isEmpty() || id == u"self" || scalar("SELECT COUNT(*) FROM contacts WHERE id = ?", {id}).toInt() > 0) {
                id = uuid();
            }
        }
        storeContact(id, collection, c, data, href, etag, false, false, &photo);
        emit notifier()->contactsChanged({id});
        return id;
    }
    const QList<ical::Object> objs = ical::split(data);
    if (objs.isEmpty()) {
        return {};
    }
    QString id = scalar("SELECT id FROM events WHERE calendar = ? AND href = ?", {collection, href}).toString();
    if (id.isEmpty()) {
        id = objs.first().uid;
        if (id.isEmpty() || scalar("SELECT COUNT(*) FROM events WHERE id = ?", {id}).toInt() > 0) {
            id = objs.first().uid + u'@' + collection;
        }
    }
    updateEventRow(id, collection, objs.first().text, href, etag, false);
    emit notifier()->eventsChanged({id});
    return id;
}

void removeFromServer(const QString &kind, const QString &id)
{
    if (kind == u"contacts") {
        exec("DELETE FROM contacts WHERE id = ?", {id});
        exec("DELETE FROM numbers WHERE contact = ?", {id});
        for (const char *ext : {".png", ".jpg"}) {
            QFile::remove(dataDir() + "/photos/" + id + ext);
        }
        emit notifier()->contactsChanged({id});
    } else {
        exec("DELETE FROM events WHERE id = ?", {id});
        emit notifier()->eventsChanged({id});
    }
}

void markClean(const QString &kind, const QString &id, const QString &href, const QString &etag)
{
    const QString table = kind == u"contacts" ? QStringLiteral("contacts") : QStringLiteral("events");
    if (scalar(QStringLiteral("SELECT deleted FROM %1 WHERE id = ?").arg(table), {id}).toBool()) {
        exec(QStringLiteral("DELETE FROM %1 WHERE id = ?").arg(table), {id});
        return;
    }
    exec(QStringLiteral("UPDATE %1 SET href = ?, etag = ?, dirty = 0 WHERE id = ?").arg(table), {href, etag, id});
    if (kind == u"contacts") {
        // Keep the card as the server now has it, so the next write keeps
        // whatever else is on it.
        exec("UPDATE contacts SET vcard = ? WHERE id = ?", {serverData("contacts", id), id});
    }
}

QString serverData(const QString &kind, const QString &id)
{
    if (kind == u"contacts") {
        QSqlQuery q = exec("SELECT data, vcard FROM contacts WHERE id = ?", {id});
        if (!q.next()) {
            return {};
        }
        QVariantMap c = fromJson(q.value(0).toString());
        if (c.value("uid").toString().isEmpty()) {
            c["uid"] = id;
        }
        return vcard::write(c, photo(id), q.value(1).toString());
    }
    return scalar("SELECT ical FROM events WHERE id = ?", {id}).toString();
}

}
