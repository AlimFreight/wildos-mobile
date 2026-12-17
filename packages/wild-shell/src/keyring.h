// The login keyring (gnome-keyring's default Secret Service collection),
// opened with the phone's PIN and with no other way in.
//
// The phone logs in without a password, so nothing opens the keyring at
// login. Every PIN unlock of the lock screen opens it here, over D-Bus, so
// the collection is on the bus at once: the first unlock makes it with the
// PIN as its password and makes it the default. gnome-keyring's own unlock
// dialog (gcr's system prompter) never appears: the shell holds its bus
// name and turns every prompt down, so an app asking while the keyring is
// still locked gets a refusal, not a window that takes the keyboard.
#pragma once

#include <QDBusContext>
#include <QDBusObjectPath>
#include <QVariantMap>
#include <QObject>

class Keyring : public QObject
{
    Q_OBJECT
public:
    explicit Keyring(QObject *parent = nullptr);

    // Claims org.gnome.keyring.SystemPrompter. False if something else
    // already holds it.
    bool registerPrompter();

    // After the PIN was accepted: open, or make, the default collection.
    void open(const QString &pin);

private:
    void withSession(const QString &pin, const QString &session);
    void unlock(const QString &collection, const QString &pin, const QString &session);
    void create(const QString &pin, const QString &session);
};

// org.gnome.keyring.internal.Prompter, answering no to everything.
class RefusingPrompter : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.gnome.keyring.internal.Prompter")
public:
    using QObject::QObject;

public slots:
    void BeginPrompting(const QDBusObjectPath &callback);
    void PerformPrompt(const QDBusObjectPath &callback, const QString &type, const QVariantMap &properties,
                       const QString &exchange);
    void StopPrompting(const QDBusObjectPath &callback);

private:
    void refuse();
};
