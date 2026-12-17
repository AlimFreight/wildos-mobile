// The store: contacts and events in one SQLite file,
// ~/.local/share/wildos/pim/pim.db, with contact photos beside it in
// photos/. Each thread gets its own connection (the sync runs on its own
// thread). Every write says what changed through Db::notifier(), from
// whichever thread made it.
#pragma once

#include <QObject>
#include <QSqlDatabase>
#include <QStringList>
#include <QVariantMap>

class Notifier : public QObject
{
    Q_OBJECT
signals:
    void contactsChanged(const QStringList &ids);
    void eventsChanged(const QStringList &ids);
    void calendarsChanged();
    void accountsChanged();
    // A local change waits to go to the account's server.
    void dirty(const QString &account);
};

namespace Db
{

// Opens (and creates or migrates) the store; dir overrides the location
// for tests.
bool open(const QString &dir = {});
QString dataDir();
QSqlDatabase conn();
Notifier *notifier();

// Contacts. A contact map is what vcard::parse gives, plus id, account,
// book, photo (a file path or empty) and self (your own card).
QVariantList contacts(const QVariantMap &query);
QVariantMap contact(const QString &id);
// Creates or updates; "photoData" (bytes or base64 text) replaces the
// photo, "removePhoto" drops it. Returns the id.
QString saveContact(const QVariantMap &contact);
void deleteContacts(const QStringList &ids);
void setStarred(const QString &id, bool starred);
QVariantMap lookupNumber(const QString &number);
QStringList starredKeys();
QVariantList favourites(int limit);
QStringList groups();
QVariantMap ownCard();
void saveOwnCard(const QVariantMap &card);
QStringList importVCards(const QString &text, const QString &book = {});
QString exportVCards(const QStringList &ids);
QByteArray photo(const QString &id);

// Address books and calendars. "local" is each one's on-phone collection.
QVariantList books();
QVariantList calendars();
QString saveCalendar(const QVariantMap &calendar);
void deleteCalendar(const QString &id);
QString defaultCalendar();
QString defaultBook();

// Events. An event map is what ical::read gives plus id, calendar, color
// and readOnly. Occurrences are ical::Occurrence as maps plus calendar,
// color and id.
QVariantList occurrences(qint64 from, qint64 to);
QVariantMap event(const QString &id);
QString saveEvent(const QVariantMap &event);
// originalStart 0 deletes the whole series.
void deleteEvent(const QString &id, qint64 originalStart);
QStringList importICalendar(const QString &text, const QString &calendar, QString *method = nullptr);
QString exportICalendar(const QStringList &ids);
QVariantMap nextEvent(qint64 from, qint64 within);
// Every (event, occurrence) reminder due in [from, to), as maps with id,
// title, location, start, end, allDay, at.
QVariantList dueReminders(qint64 from, qint64 to);
bool markFired(const QString &key);

// Accounts (CardDAV and CalDAV servers the person adds).
QVariantList accounts();
QVariantMap account(const QString &id);
QString saveAccount(const QVariantMap &account);
void removeAccount(const QString &id);
void setAccountState(const QString &id, const QString &state, const QString &message);

// What the sync needs.
struct Item {
    QString id, href, etag, data;
    bool dirty = false, deleted = false;
};
void saveCollection(const QString &kind, const QVariantMap &collection);
QVariantList collections(const QString &kind, const QString &account);
void removeCollection(const QString &kind, const QString &id);
void setCollectionToken(const QString &kind, const QString &id, const QString &token);
QList<Item> items(const QString &kind, const QString &collection);
// Stores what the server has for href; returns the item's id.
QString putFromServer(const QString &kind, const QString &collection, const QString &href, const QString &etag,
                      const QString &data);
void removeFromServer(const QString &kind, const QString &id);
void markClean(const QString &kind, const QString &id, const QString &href, const QString &etag);
QString serverData(const QString &kind, const QString &id);

}
