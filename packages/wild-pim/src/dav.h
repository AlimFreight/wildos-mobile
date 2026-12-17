// CardDAV (RFC 6352) and CalDAV (RFC 4791) sync with the person's own
// servers: Nextcloud, Radicale, Fastmail, Baïkal, iCloud with an app
// password, anything standard. Nothing goes anywhere else; there is no
// Wild OS server in between.
//
// It runs on a thread of its own with blocking requests, one account at a
// time. Local changes go up first, each guarded by the item's ETag, so a
// change made on another device in the meantime is never overwritten:
// that item's server version wins and comes down in the same sync.
#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantMap>

class QNetworkAccessManager;

class Sync : public QObject
{
    Q_OBJECT
public:
    explicit Sync(QObject *parent = nullptr);

public slots:
    // Finds the address books and calendars at url and adds the account;
    // answers with added(token, id) or failed(token, message).
    void addAccount(const QString &token, const QString &url, const QString &user, const QString &password);
    void syncAccount(const QString &id);
    void syncAll();

signals:
    void added(const QString &token, const QString &id);
    void failed(const QString &token, const QString &message);
    void finished(const QString &id, bool ok);

private:
    struct Reply {
        int status = 0;
        QByteArray body;
        QByteArray etag;
        QString error;
    };
    Reply request(const QByteArray &verb, const QString &url, const QByteArray &body = {},
                  const QList<QPair<QByteArray, QByteArray>> &headers = {});
    bool discover(const QString &url, QString *principal, QVariantList *books, QVariantList *calendars, QString *error);
    QVariantList listCollections(const QString &home, const QString &account, bool contacts);
    bool syncCollection(const QString &kind, const QVariantMap &collection, QString *error);
    QString absolute(const QString &href) const;

    QNetworkAccessManager *m_nam = nullptr;
    QString m_base;
    QString m_user;
    QString m_password;
};
