#pragma once

// New messages as the shell's notifications, one per chat, with Reply typed
// straight into the notification and Mark as read. TDLib decides what is
// worth a notification (muted chats, mentions, messages read on another
// device), through its notification groups; this only shows them.

#include <QHash>
#include <QJsonObject>
#include <QObject>

class Telegram;

class Notifier : public QObject
{
    Q_OBJECT
public:
    Notifier(Telegram *tg, QObject *parent = nullptr);
    // While the window is on screen with this chat open, nothing is shown
    // for it: the person is reading it.
    void setActive(bool active) { m_active = active; }

signals:
    void openChat(qint64 chatId);

private slots:
    void actionInvoked(uint id, const QString &action);
    void replied(uint id, const QString &text);

private:
    void onUpdate(const QJsonObject &u);
    void show(int group, qint64 chatId, const QJsonObject &notification, int total);
    void close(int group);

    Telegram *m_tg;
    bool m_active = false;
    QHash<int, uint> m_shown;    // TDLib group id -> notification id
    QHash<uint, qint64> m_chats; // notification id -> chat id
    QHash<uint, qint64> m_lastMessage;
};
