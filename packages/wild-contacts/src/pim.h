// The Contacts app's way to wild-pim (org.wildos.Pim, D101), plus the
// emergency information the lock screen shows (emergency.conf, which
// Settings > Safety and emergency also writes).
#pragma once

#include <QDBusMessage>
#include <QObject>
#include <QVariantMap>

class Pim : public QObject
{
    Q_OBJECT
    // Goes up whenever contacts, accounts or emergency.conf change, so
    // bindings that read through the invokables below refresh.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
public:
    explicit Pim(QObject *parent = nullptr);
    int revision() const { return m_revision; }
    bool available() const { return m_available; }

    Q_INVOKABLE QVariantList list(const QVariantMap &query = {});
    Q_INVOKABLE QVariantMap get(const QString &id);
    Q_INVOKABLE QString save(const QVariantMap &contact);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void setStarred(const QString &id, bool starred);
    Q_INVOKABLE QVariantList favourites();
    Q_INVOKABLE QStringList groups();
    Q_INVOKABLE QVariantList books();
    Q_INVOKABLE QVariantMap ownCard();
    Q_INVOKABLE void saveOwnCard(const QVariantMap &card);

    // .vcf files in Downloads and Documents, newest first: path, name, when.
    Q_INVOKABLE QVariantList vcfFiles();
    // Returns how many contacts came in, or -1 if the file could not be read.
    Q_INVOKABLE int importFile(const QString &path);
    // Writes the contacts to Downloads and returns the file's path.
    Q_INVOKABLE QString exportToDownloads(const QStringList &ids, const QString &name);

    Q_INVOKABLE QVariantList accounts();
    Q_INVOKABLE void addAccount(const QString &url, const QString &user, const QString &password);
    Q_INVOKABLE void removeAccount(const QString &id);
    Q_INVOKABLE void syncNow(const QString &id);

    // emergency.conf: showOnLockScreen, contacts ([{name, number}]) and the
    // medical/* keys, as Settings and the shell read them.
    Q_INVOKABLE QVariantMap emergency();
    Q_INVOKABLE void setEmergency(const QString &key, const QVariant &value);
    Q_INVOKABLE void addEmergencyContact(const QString &name, const QString &number);
    Q_INVOKABLE void removeEmergencyContact(const QString &number);

    // Opens another app through its URL scheme (tel:, sms:, mailto:).
    Q_INVOKABLE void open(const QString &url);

signals:
    void changed();
    void availableChanged();
    void accountAdded(const QString &id);
    void accountFailed(const QString &message);

private slots:
    void onChanged();

private:
    QDBusMessage call(const QString &iface, const QString &method, const QVariantList &args = {});
    void bump();

    int m_revision = 0;
    bool m_available = false;
};
