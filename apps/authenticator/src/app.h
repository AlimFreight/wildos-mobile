// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "crypto.h"
#include "vault.h"

#include <QAbstractListModel>
#include <QDateTime>
#include <QJsonArray>
#include <QObject>
#include <QTimer>
#include <QVariantList>

// The accounts, with their current codes, filtered by the search text.
class Accounts : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
public:
    enum Role { Uuid = Qt::UserRole + 1, Issuer, Name, Type, Code, Period, Digits, Counter };
    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString filter() const { return m_filter; }
    void setFilter(const QString &f);

    void reset(const QList<otp::Entry> *entries);
    // Recomputes the codes, for the time now.
    void refresh();

signals:
    void filterChanged();
    void countChanged();

private:
    void rebuild();

    const QList<otp::Entry> *m_entries = nullptr;
    QList<int> m_rows; // indexes into m_entries that match the filter
    QStringList m_codes;
    QString m_filter;
};

class Authenticator : public QObject
{
    Q_OBJECT
    // setup (no vault yet), locked, unlocked
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(Accounts *accounts READ accounts CONSTANT)
    Q_PROPERTY(int total READ total NOTIFY contentChanged)
    Q_PROPERTY(bool documentsAvailable READ documentsAvailable CONSTANT)
    Q_PROPERTY(QString documentsFolder READ documentsFolder CONSTANT)
    Q_PROPERTY(bool backupsOn READ backupsOn WRITE setBackupsOn NOTIFY settingsChanged)
    Q_PROPERTY(QString lastBackup READ lastBackup NOTIFY settingsChanged)
    // Seconds away from the app before it locks itself; 0 locks at once.
    Q_PROPERTY(int lockAfter READ lockAfter WRITE setLockAfter NOTIFY settingsChanged)
    Q_PROPERTY(bool pinUnlockSupported READ pinUnlockSupported NOTIFY pinChanged)
    Q_PROPERTY(bool pinUnlockOn READ pinUnlockOn NOTIFY pinChanged)
    Q_PROPERTY(QString pendingUri READ pendingUri NOTIFY pendingUriChanged)

public:
    explicit Authenticator(QObject *parent = nullptr);
    ~Authenticator() override;

    QString state() const { return m_state; }
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }
    Accounts *accounts() { return &m_accounts; }
    int total() const { return int(m_content.entries.size()); }
    bool documentsAvailable() const;
    QString documentsFolder() const;
    bool backupsOn() const;
    void setBackupsOn(bool on);
    QString lastBackup() const;
    int lockAfter() const;
    void setLockAfter(int seconds);
    bool pinUnlockSupported() const { return m_pinSupported; }
    bool pinUnlockOn() const;
    QString pendingUri() const { return m_pendingUri; }
    void setPendingUri(const QString &uri);

    Q_INVOKABLE void create(const QString &password);
    Q_INVOKABLE void unlock(const QString &password);
    Q_INVOKABLE void unlockWithPin();
    Q_INVOKABLE void lock();
    Q_INVOKABLE void changePassword(const QString &current, const QString &next);
    Q_INVOKABLE void setPinUnlock(bool on);

    // Adds what the text holds: an otpauth:// or otpauth-migration:// link.
    // Returns how many accounts were added; error() says why if none.
    Q_INVOKABLE int addText(const QString &text);
    Q_INVOKABLE bool addManual(const QString &issuer, const QString &name, const QString &secret,
                               const QString &type, const QString &algorithm, int digits, int period);
    Q_INVOKABLE QString clipboardText() const;
    Q_INVOKABLE void edit(const QString &uuid, const QString &issuer, const QString &name);
    Q_INVOKABLE void remove(const QString &uuid);
    Q_INVOKABLE void nextHotp(const QString &uuid);
    Q_INVOKABLE void copyCode(const QString &uuid);
    Q_INVOKABLE QVariantMap details(const QString &uuid) const;
    // Once a second while the codes are on screen.
    Q_INVOKABLE void tick();

    // Files in Documents that look like backups from another app, newest first.
    Q_INVOKABLE QVariantList importableFiles() const;
    Q_INVOKABLE void importFile(const QString &path, const QString &password);
    Q_INVOKABLE void exportVault();

    // From the window: the app went to the background or came back.
    Q_INVOKABLE void setActive(bool active);

signals:
    void stateChanged();
    void busyChanged();
    void errorChanged();
    void contentChanged();
    void settingsChanged();
    void pinChanged();
    void pendingUriChanged();
    void copied(const QString &what);
    void imported(int added, int duplicates, const QStringList &skipped);
    void importNeedsPassword(const QString &path, bool wrongPassword);
    void exported(const QString &path);
    void passwordChanged();

private:
    QString vaultPath() const;
    void setState(const QString &s);
    void setBusy(bool b);
    void setError(const QString &e);
    bool save();
    void backup(const QByteArray &bytes);
    void opened(vault::File file, crypto::SecureBytes key);
    int merge(const QList<otp::Entry> &incoming, int *duplicates);
    void clearClipboard();
    void probePin();
    QByteArray exportBytes() const;

    QString m_state;
    bool m_busy = false;
    QString m_error;
    QString m_pendingUri;
    crypto::SecureBytes m_master;
    QJsonArray m_slots;
    vault::Content m_content;
    Accounts m_accounts;
    QTimer m_clipboardTimer;
    QString m_copiedText;
    QDateTime m_leftAt;
    QDateTime m_lastTick;
    bool m_pinSupported = false;
};
