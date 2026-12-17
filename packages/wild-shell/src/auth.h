// Checks the user's PIN with PAM (service "wild-shell") off the UI thread.
#pragma once

#include <QObject>

class Keyring;

class Auth : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
public:
    explicit Auth(QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    Q_INVOKABLE void check(const QString &pin);
    // The same check for a PIN that unlocks nothing (Require PIN to power
    // off): only verified() follows.
    Q_INVOKABLE void verify(const QString &pin);
    // A PIN that unlocks the phone also opens the login keyring.
    void setKeyring(Keyring *keyring) { m_keyring = keyring; }

signals:
    void busyChanged();
    void succeeded();
    void failed();
    void verified(bool ok);

private:
    void run(const QString &pin, bool unlock);

    bool m_busy = false;
    Keyring *m_keyring = nullptr;
};
