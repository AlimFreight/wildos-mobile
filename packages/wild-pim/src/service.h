// org.wildos.Pim on the session bus, object /org/wildos/Pim. Four
// interfaces (data/org.wildos.Pim.xml has them in full):
//
//   org.wildos.Pim.Contacts   contacts, stars, your own card, vCard
//   org.wildos.Pim.Calendar   calendars, events, occurrences, iCalendar
//   org.wildos.Pim.Accounts   CardDAV and CalDAV accounts and their sync
//   org.wildos.Pim.Apps       the app runtime's way in for sandboxed apps
//
// System parts (Phone, Messages, the shell, Contacts, Settings) call the
// first three directly. Sandboxed apps never see the bus name: wild-apps'
// broker checks the app's contacts or calendar permission and calls
// Apps.Call for it with the app's id, which it knows for certain.
#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

class Sync;

class Service : public QObject
{
    Q_OBJECT
public:
    explicit Service(Sync *sync, QObject *parent = nullptr);
    Sync *sync() const { return m_sync; }
    void requestSync(const QString &account, int delayMs);

private:
    Sync *m_sync;
    QHash<QString, QTimer *> m_pending;
    QTimer m_periodic;
};

class ContactsAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Pim.Contacts")
public:
    explicit ContactsAdaptor(Service *parent);

public slots:
    QVariantList List(const QVariantMap &query);
    QVariantMap Get(const QString &id);
    QString Save(const QVariantMap &contact);
    void Delete(const QStringList &ids);
    void SetStarred(const QString &id, bool starred);
    QVariantMap Lookup(const QString &number);
    bool IsStarred(const QString &number);
    QStringList StarredNumbers();
    QVariantList Favourites(int limit);
    QStringList Groups();
    QVariantList AddressBooks();
    QVariantMap OwnCard();
    void SaveOwnCard(const QVariantMap &card);
    QStringList ImportVCard(const QString &text, const QString &book);
    QString ExportVCard(const QStringList &ids);

signals:
    void Changed(const QStringList &ids);

private:
    QSet<QString> m_changed;
    QTimer m_coalesce;
};

class CalendarAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Pim.Calendar")
public:
    explicit CalendarAdaptor(Service *parent);

public slots:
    QVariantList Calendars();
    QString SaveCalendar(const QVariantMap &calendar);
    void DeleteCalendar(const QString &id);
    QVariantList Occurrences(qint64 from, qint64 to);
    QVariantMap Get(const QString &id);
    QString Save(const QVariantMap &event);
    void Delete(const QString &id, qint64 occurrence);
    QVariantMap ImportICalendar(const QString &text, const QString &calendar);
    QString ExportICalendar(const QStringList &ids);
    QVariantMap NextEvent(qint64 from, qint64 within);

signals:
    void Changed(const QStringList &ids);
    void CalendarsChanged();

private:
    QSet<QString> m_changed;
    QTimer m_coalesce;
};

class AccountsAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Pim.Accounts")
public:
    explicit AccountsAdaptor(Service *parent);

public slots:
    QVariantList List();
    QString Add(const QString &url, const QString &user, const QString &password, const QDBusMessage &msg);
    void Remove(const QString &id);
    void SyncNow(const QString &id);

signals:
    void Changed();

private:
    Service *m_service;
    QHash<QString, QDBusMessage> m_waiting;
};

class AppsAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Pim.Apps")
public:
    explicit AppsAdaptor(Service *parent);

public slots:
    // scope is contacts or calendar; args and the answer are JSON objects.
    // The broker has already checked that appId may use scope.
    QString Call(const QString &appId, const QString &scope, const QString &method, const QString &args);
};
