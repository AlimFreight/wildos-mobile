// Text messages through ModemManager's Messaging interface. Received texts
// are copied into the Store and then removed from the modem, so the SIM
// never fills up; sent texts go out only through the modem.
#pragma once

#include "modem.h"
#include "store.h"

#include <QObject>
#include <QSet>

class Texts : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int typingThread READ typingThread NOTIFY typingChanged)
public:
    Texts(Modem *modem, Store *store, bool demo, QObject *parent = nullptr);

    // Demo mode only: the thread showing the typing dots.
    int typingThread() const { return m_typing; }

    // Returns false when there is no way to send (no modem, no network).
    Q_INVOKABLE bool send(int thread, const QString &text);
    Q_INVOKABLE void retry(int messageId);

signals:
    void typingChanged();
    void received(int thread, const QString &from, const QString &text);

private slots:
    void onAdded(const QDBusObjectPath &path, bool received);

private:
    void watchMessaging();
    void take(const QString &smsPath);
    void sendThroughModem(int messageId, const QString &number, const QString &text);

    Modem *m_modem;
    Store *m_store;
    bool m_demo = false;
    QString m_messagingPath;
    QSet<QString> m_taken;
    int m_typing = -1;
};
