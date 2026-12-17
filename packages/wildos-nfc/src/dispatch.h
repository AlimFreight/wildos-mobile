// What happens when a tag is read: a notification saying what is on it,
// with the button that does the useful thing. Nothing is opened, joined or
// saved until that button is pressed, so a tag stuck under a table cannot
// send the phone anywhere by itself.
#pragma once

#include "ndef.h"

#include <QDateTime>
#include <QHash>
#include <QObject>

class Session;

class Dispatcher : public QObject
{
    Q_OBJECT
public:
    explicit Dispatcher(Session *session, QObject *parent = nullptr);

    void handle(const ndef::Action &action);

private slots:
    void onAction(uint id, const QString &key);
    void onClosed(uint id, uint reason);

private:
    uint notify(const QString &summary, const QString &body, const QStringList &actions);
    void open(const QString &uri);
    void copy(const QString &text);
    void joinWifi(const ndef::Wifi &wifi);
    void addWifi(const ndef::Wifi &wifi, const QString &device);
    void saveContact(const ndef::Action &action);
    void launch(const QStringList &command);

    Session *m_session;
    // The notification on screen for the last tag, replaced by the next.
    uint m_current = 0;
    QHash<uint, ndef::Action> m_pending;
    // neard reports one tag several times (once per record type matched,
    // and again for Wi-Fi through the handover agent).
    QString m_lastKey;
    QDateTime m_lastAt;
};
