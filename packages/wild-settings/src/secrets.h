// Passwords and passkeys: what the phone keeps in the Secret Service
// (gnome-keyring, org.freedesktop.secrets) and the Wi-Fi passwords
// NetworkManager keeps. Listing shows names only; a password is shown only
// within a minute of the person typing their PIN again (checked through
// PAM, as the lock screen does).
#pragma once

#include <functional>
#include <QDBusObjectPath>
#include <QElapsedTimer>
#include <QObject>
#include <QVariantList>

class Secrets : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool locked READ locked NOTIFY changed)
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(QVariantList wifi READ wifi NOTIFY changed)
    Q_PROPERTY(bool unlocked READ unlocked NOTIFY unlockedChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY unlockedChanged)
    Q_PROPERTY(bool passkeysSupported READ passkeysSupported CONSTANT)
    // The keyring's default collection exists and is open. Wild OS logs in
    // without a password, so PAM never makes or opens one: Settings makes
    // it with the PIN as its password and opens it when the PIN is typed.
    Q_PROPERTY(bool keyringReady READ keyringReady NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
public:
    explicit Secrets(QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool locked() const { return m_locked; }
    QVariantList items() const { return m_items; }
    QVariantList wifi() const { return m_wifi; }
    bool unlocked() const;
    bool checking() const { return m_checking; }
    // No platform authenticator (FIDO2/WebAuthn) exists on Wild OS yet.
    bool passkeysSupported() const { return false; }
    QString summary() const;
    bool keyringReady() const { return m_keyringReady; }

    Q_INVOKABLE void refresh();
    // Checks the PIN; unlocked turns true for a minute if it is right.
    Q_INVOKABLE void checkPin(const QString &pin);
    Q_INVOKABLE void lock();
    // Changes the PIN everywhere it is used: the data partition's key
    // (through the helper; it refuses unless the old PIN opens the disk),
    // then the account with passwd (PAM's password phase, service passwd),
    // then the default keyring collection's password over D-Bus
    // (ChangeWithMasterPassword). pinChanged(ok, message) reports it.
    // type: what the new secret is (pin, password or pattern), kept with
    // the disk so the start-up unlock screen asks for the same.
    Q_INVOKABLE void changePin(const QString &oldPin, const QString &newPin, const QString &type = QStringLiteral("pin"));
    // The password of an item (a Secret Service path or a NetworkManager
    // connection path); empty unless unlocked.
    Q_INVOKABLE QString reveal(const QString &path);
    Q_INVOKABLE bool remove(const QString &path);

    // For Settings' own secrets (the backup password): stores or finds an
    // item by its attributes, without the PIN, as any app may.
    Q_INVOKABLE bool store(const QString &label, const QVariantMap &attributes, const QString &secret);
    Q_INVOKABLE QString lookup(const QVariantMap &attributes);

signals:
    void changed();
    void unlockedChanged();
    void pinChecked(bool ok);
    void pinChanged(bool ok, const QString &message);

private:
    QString openSession();
    QString defaultCollection();
    bool openKeyring(const QString &pin);
    // Runs the helper's disk-pin: done(ok, why) with the helper's reason.
    void changeDiskPin(const QString &oldPin, const QString &newPin, const QString &type,
                       const std::function<void(bool, const QString &)> &done);
    void changeAccountPin(const QString &oldPin, const QString &newPin);
    void loadWifi();

    bool m_available = false;
    bool m_locked = false;
    QVariantList m_items;
    QVariantList m_wifi;
    QString m_session;
    QElapsedTimer m_unlockedAt;
    bool m_checking = false;
    bool m_keyringReady = false;
};
