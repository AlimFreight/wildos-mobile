#include "service.h"

#include "dav.h"
#include "db.h"
#include "secrets.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusVariant>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

namespace
{

// Values nested inside a{sv} (a contact's numbers, an event's reminders)
// arrive as raw D-Bus arguments; the store wants plain maps and lists.
QVariant plain(const QVariant &v);

QVariant readArgument(const QDBusArgument &arg)
{
    switch (arg.currentType()) {
    case QDBusArgument::BasicType:
        return arg.asVariant();
    case QDBusArgument::VariantType: {
        QDBusVariant dv;
        arg >> dv;
        return plain(dv.variant());
    }
    case QDBusArgument::MapType: {
        QVariantMap m;
        arg.beginMap();
        while (!arg.atEnd()) {
            arg.beginMapEntry();
            QString key;
            arg >> key;
            m.insert(key, readArgument(arg));
            arg.endMapEntry();
        }
        arg.endMap();
        return m;
    }
    case QDBusArgument::ArrayType: {
        QVariantList l;
        arg.beginArray();
        while (!arg.atEnd()) {
            l << readArgument(arg);
        }
        arg.endArray();
        return l;
    }
    default:
        return {};
    }
}

QVariant plain(const QVariant &v)
{
    if (v.metaType() == QMetaType::fromType<QDBusVariant>()) {
        return plain(v.value<QDBusVariant>().variant());
    }
    if (v.metaType() == QMetaType::fromType<QDBusArgument>()) {
        return readArgument(v.value<QDBusArgument>());
    }
    if (v.metaType() == QMetaType::fromType<QVariantMap>()) {
        QVariantMap m = v.toMap();
        for (auto it = m.begin(); it != m.end(); ++it) {
            it.value() = plain(it.value());
        }
        return m;
    }
    if (v.metaType() == QMetaType::fromType<QVariantList>()) {
        QVariantList l = v.toList();
        for (QVariant &e : l) {
            e = plain(e);
        }
        return l;
    }
    return v;
}

QVariantMap plainMap(const QVariantMap &m)
{
    return plain(m).toMap();
}

const int kPeriodMs = 30 * 60 * 1000;

// Apps get what a contact holds, but never a path into the person's home.
QVariantMap forApp(QVariantMap c)
{
    c["hasPhoto"] = !c.value("photo").toString().isEmpty();
    c.remove("photo");
    c.remove("self");
    return c;
}

QString json(const QVariantMap &m)
{
    QVariantMap out = m;
    out.insert("ok", true);
    return QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(out)).toJson(QJsonDocument::Compact));
}

QString jsonError(const QString &error)
{
    return QString::fromUtf8(QJsonDocument(QJsonObject{{"ok", false}, {"error", error}}).toJson(QJsonDocument::Compact));
}

}

Service::Service(Sync *sync, QObject *parent) : QObject(parent), m_sync(sync)
{
    m_periodic.setInterval(kPeriodMs);
    m_periodic.setTimerType(Qt::VeryCoarseTimer);
    connect(&m_periodic, &QTimer::timeout, this, [this] { QMetaObject::invokeMethod(m_sync, "syncAll", Qt::QueuedConnection); });
    m_periodic.start();
    connect(Db::notifier(), &Notifier::dirty, this, [this](const QString &account) { requestSync(account, 5000); });
}

void Service::requestSync(const QString &account, int delayMs)
{
    if (account.isEmpty()) {
        return;
    }
    QTimer *t = m_pending.value(account);
    if (!t) {
        t = new QTimer(this);
        t->setSingleShot(true);
        connect(t, &QTimer::timeout, this, [this, account] {
            QMetaObject::invokeMethod(m_sync, "syncAccount", Qt::QueuedConnection, Q_ARG(QString, account));
        });
        m_pending.insert(account, t);
    }
    t->start(delayMs);
}

ContactsAdaptor::ContactsAdaptor(Service *parent) : QDBusAbstractAdaptor(parent)
{
    m_coalesce.setSingleShot(true);
    m_coalesce.setInterval(200);
    connect(&m_coalesce, &QTimer::timeout, this, [this] {
        const QStringList ids(m_changed.cbegin(), m_changed.cend());
        m_changed.clear();
        emit Changed(ids);
    });
    connect(Db::notifier(), &Notifier::contactsChanged, this, [this](const QStringList &ids) {
        for (const QString &id : ids) {
            m_changed.insert(id);
        }
        if (!m_coalesce.isActive()) {
            m_coalesce.start();
        }
    });
}

QVariantList ContactsAdaptor::List(const QVariantMap &query) { return Db::contacts(plainMap(query)); }
QVariantMap ContactsAdaptor::Get(const QString &id) { return Db::contact(id); }
QString ContactsAdaptor::Save(const QVariantMap &contact) { return Db::saveContact(plainMap(contact)); }
void ContactsAdaptor::Delete(const QStringList &ids) { Db::deleteContacts(ids); }
void ContactsAdaptor::SetStarred(const QString &id, bool starred) { Db::setStarred(id, starred); }
QVariantMap ContactsAdaptor::Lookup(const QString &number) { return Db::lookupNumber(number); }
QStringList ContactsAdaptor::StarredNumbers() { return Db::starredKeys(); }
QVariantList ContactsAdaptor::Favourites(int limit) { return Db::favourites(limit); }
QStringList ContactsAdaptor::Groups() { return Db::groups(); }
QVariantList ContactsAdaptor::AddressBooks() { return Db::books(); }
QVariantMap ContactsAdaptor::OwnCard() { return Db::ownCard(); }
void ContactsAdaptor::SaveOwnCard(const QVariantMap &card) { Db::saveOwnCard(plainMap(card)); }
QStringList ContactsAdaptor::ImportVCard(const QString &text, const QString &book) { return Db::importVCards(text, book); }
QString ContactsAdaptor::ExportVCard(const QStringList &ids) { return Db::exportVCards(ids); }

bool ContactsAdaptor::IsStarred(const QString &number)
{
    const QVariantMap c = Db::lookupNumber(number);
    return c.value("starred").toBool();
}

CalendarAdaptor::CalendarAdaptor(Service *parent) : QDBusAbstractAdaptor(parent)
{
    m_coalesce.setSingleShot(true);
    m_coalesce.setInterval(200);
    connect(&m_coalesce, &QTimer::timeout, this, [this] {
        const QStringList ids(m_changed.cbegin(), m_changed.cend());
        m_changed.clear();
        emit Changed(ids);
    });
    connect(Db::notifier(), &Notifier::eventsChanged, this, [this](const QStringList &ids) {
        for (const QString &id : ids) {
            m_changed.insert(id);
        }
        if (!m_coalesce.isActive()) {
            m_coalesce.start();
        }
    });
    connect(Db::notifier(), &Notifier::calendarsChanged, this, &CalendarAdaptor::CalendarsChanged);
}

QVariantList CalendarAdaptor::Calendars() { return Db::calendars(); }
QString CalendarAdaptor::SaveCalendar(const QVariantMap &calendar) { return Db::saveCalendar(plainMap(calendar)); }
void CalendarAdaptor::DeleteCalendar(const QString &id) { Db::deleteCalendar(id); }
QVariantList CalendarAdaptor::Occurrences(qint64 from, qint64 to) { return Db::occurrences(from, to); }
QVariantMap CalendarAdaptor::Get(const QString &id) { return Db::event(id); }
QString CalendarAdaptor::Save(const QVariantMap &event) { return Db::saveEvent(plainMap(event)); }
void CalendarAdaptor::Delete(const QString &id, qint64 occurrence) { Db::deleteEvent(id, occurrence); }
QString CalendarAdaptor::ExportICalendar(const QStringList &ids) { return Db::exportICalendar(ids); }
QVariantMap CalendarAdaptor::NextEvent(qint64 from, qint64 within) { return Db::nextEvent(from, within); }

QVariantMap CalendarAdaptor::ImportICalendar(const QString &text, const QString &calendar)
{
    QString method;
    const QStringList ids = Db::importICalendar(text, calendar, &method);
    return {{"ids", ids}, {"method", method}};
}

AccountsAdaptor::AccountsAdaptor(Service *parent) : QDBusAbstractAdaptor(parent), m_service(parent)
{
    connect(Db::notifier(), &Notifier::accountsChanged, this, &AccountsAdaptor::Changed);
    connect(parent->sync(), &Sync::added, this, [this](const QString &token, const QString &id) {
        if (m_waiting.contains(token)) {
            QDBusConnection::sessionBus().send(m_waiting.take(token).createReply(id));
        }
    });
    connect(parent->sync(), &Sync::failed, this, [this](const QString &token, const QString &message) {
        if (m_waiting.contains(token)) {
            QDBusConnection::sessionBus().send(
                m_waiting.take(token).createErrorReply(QStringLiteral("org.wildos.Pim.Error.Account"), message));
        }
    });
}

QVariantList AccountsAdaptor::List() { return Db::accounts(); }

QString AccountsAdaptor::Add(const QString &url, const QString &user, const QString &password, const QDBusMessage &msg)
{
    // Finding the collections takes several round trips; answer when done.
    msg.setDelayedReply(true);
    const QString token = QUuid::createUuid().toString();
    m_waiting.insert(token, msg);
    QMetaObject::invokeMethod(m_service->sync(), "addAccount", Qt::QueuedConnection, Q_ARG(QString, token),
                              Q_ARG(QString, url), Q_ARG(QString, user), Q_ARG(QString, password));
    return {};
}

void AccountsAdaptor::Remove(const QString &id)
{
    Db::removeAccount(id);
    secrets::remove(id);
}

void AccountsAdaptor::SyncNow(const QString &id)
{
    if (id.isEmpty()) {
        QMetaObject::invokeMethod(m_service->sync(), "syncAll", Qt::QueuedConnection);
    } else {
        m_service->requestSync(id, 0);
    }
}

AppsAdaptor::AppsAdaptor(Service *parent) : QDBusAbstractAdaptor(parent) {}

QString AppsAdaptor::Call(const QString &appId, const QString &scope, const QString &method, const QString &argsText)
{
    const QVariantMap a = QJsonDocument::fromJson(argsText.toUtf8()).object().toVariantMap();
    qInfo("wild-pim: %s: %s.%s", qPrintable(appId), qPrintable(scope), qPrintable(method));
    if (scope == u"contacts") {
        if (method == u"list") {
            QVariantList out;
            for (const QVariant &c : Db::contacts(a)) {
                out << forApp(c.toMap());
            }
            return json({{"contacts", out}});
        }
        if (method == u"get") {
            const QVariantMap c = Db::contact(a.value("id").toString());
            return json({{"contact", c.isEmpty() || c.value("self").toBool() ? QVariantMap() : forApp(c)}});
        }
        if (method == u"save") {
            QVariantMap c = a.value("contact").toMap();
            c.remove("self");
            if (c.value("id").toString() == Db::ownCard().value("id").toString()) {
                c.remove("id");
            }
            return json({{"id", Db::saveContact(c)}});
        }
        if (method == u"delete") {
            QStringList ids = a.value("ids").toStringList();
            ids.removeAll(Db::ownCard().value("id").toString());
            Db::deleteContacts(ids);
            return json({});
        }
        if (method == u"star") {
            Db::setStarred(a.value("id").toString(), a.value("starred").toBool());
            return json({});
        }
        if (method == u"lookup") {
            QVariantMap c = Db::lookupNumber(a.value("number").toString());
            if (c.value("id") == Db::ownCard().value("id")) {
                c.clear();
            }
            c.remove("photo");
            return json({{"contact", c}});
        }
        if (method == u"groups") {
            return json({{"groups", Db::groups()}});
        }
        if (method == u"importVCard") {
            return json({{"ids", Db::importVCards(a.value("text").toString())}});
        }
        if (method == u"exportVCard") {
            return json({{"text", Db::exportVCards(a.value("ids").toStringList())}});
        }
        if (method == u"photo") {
            return json({{"data", QString::fromLatin1(Db::photo(a.value("id").toString()).toBase64())}});
        }
    } else if (scope == u"calendar") {
        if (method == u"calendars") {
            return json({{"calendars", Db::calendars()}});
        }
        if (method == u"occurrences") {
            return json({{"occurrences", Db::occurrences(a.value("from").toLongLong(), a.value("to").toLongLong())}});
        }
        if (method == u"get") {
            return json({{"event", Db::event(a.value("id").toString())}});
        }
        if (method == u"save") {
            const QString id = Db::saveEvent(a.value("event").toMap());
            return id.isEmpty() ? jsonError("read-only") : json({{"id", id}});
        }
        if (method == u"delete") {
            Db::deleteEvent(a.value("id").toString(), a.value("occurrence").toLongLong());
            return json({});
        }
        if (method == u"importICalendar") {
            QString m;
            const QStringList ids = Db::importICalendar(a.value("text").toString(), a.value("calendar").toString(), &m);
            return json({{"ids", ids}, {"method", m}});
        }
        if (method == u"exportICalendar") {
            return json({{"text", Db::exportICalendar(a.value("ids").toStringList())}});
        }
        if (method == u"next") {
            return json({{"event", Db::nextEvent(a.value("from").toLongLong(), a.value("within").toLongLong())}});
        }
        if (method == u"saveCalendar") {
            QVariantMap c = a.value("calendar").toMap();
            return json({{"id", Db::saveCalendar(c)}});
        }
    }
    return jsonError("unknown-method");
}
