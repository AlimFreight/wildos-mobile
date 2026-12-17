#pragma once

// The app's view of the account: sign-in, the connection, and every chat,
// person, group and file TDLib has told it about. Models and pages read from
// here; every change arrives as a TDLib update and is applied in order.

#include "td.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QUrl>
#include <QVariantMap>

class Telegram : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool configured READ configured CONSTANT)
    Q_PROPERTY(bool demo READ demo CONSTANT)
    Q_PROPERTY(bool testDc READ testDc CONSTANT)
    // unconfigured, starting, phone, code, password, registration, email,
    // other-device, ready, closing, closed
    Q_PROPERTY(QString authState READ authState NOTIFY authStateChanged)
    Q_PROPERTY(QString codeHint READ codeHint NOTIFY authStateChanged)
    Q_PROPERTY(int codeLength READ codeLength NOTIFY authStateChanged)
    Q_PROPERTY(QString passwordHint READ passwordHint NOTIFY authStateChanged)
    Q_PROPERTY(QString phoneNumber READ phoneNumber NOTIFY authStateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    // waiting-network, connecting, updating, ready
    Q_PROPERTY(QString connection READ connection NOTIFY connectionChanged)
    Q_PROPERTY(int unreadChats READ unreadChats NOTIFY unreadChanged)
    Q_PROPERTY(int unreadArchived READ unreadArchived NOTIFY unreadChanged)
    Q_PROPERTY(qint64 myId READ myId NOTIFY authStateChanged)
    Q_PROPERTY(QString myName READ myName NOTIFY meChanged)
    Q_PROPERTY(QString myPhone READ myPhone NOTIFY meChanged)
    Q_PROPERTY(bool hasArchive READ hasArchive NOTIFY archiveChanged)
    Q_PROPERTY(qint64 openChatId READ openChatId WRITE setOpenChatId NOTIFY openChatIdChanged)
    // The person's chat folders, [{ id, name }], shown as tabs.
    Q_PROPERTY(QVariantList folders READ folders NOTIFY foldersChanged)

public:
    Telegram(bool demo, QObject *parent = nullptr);

    // Credentials are fixed at build time (WILD_CHAT_API_ID and
    // WILD_CHAT_API_HASH, README.md); without them nothing is sent anywhere.
    bool configured() const;
    bool demo() const { return m_demo; }
    bool testDc() const { return m_testDc; }
    QString authState() const { return m_authState; }
    QString codeHint() const { return m_codeHint; }
    int codeLength() const { return m_codeLength; }
    QString passwordHint() const { return m_passwordHint; }
    QString phoneNumber() const { return m_phone; }
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }
    QString connection() const { return m_connection; }
    int unreadChats() const { return m_unreadMain; }
    int unreadArchived() const { return m_unreadArchive; }
    qint64 myId() const { return m_myId; }
    QString myName() const;
    QString myPhone() const;
    bool hasArchive() const { return m_hasArchive; }
    qint64 openChatId() const { return m_openChat; }
    QVariantList folders() const { return m_folders; }
    void setOpenChatId(qint64 id);

    void start();
    Td *td() { return &m_td; }

    Q_INVOKABLE void submitPhone(const QString &phone);
    Q_INVOKABLE void submitCode(const QString &code);
    Q_INVOKABLE void submitPassword(const QString &password);
    Q_INVOKABLE void submitName(const QString &first, const QString &last);
    Q_INVOKABLE void resendCode();
    Q_INVOKABLE void restartSignIn();
    Q_INVOKABLE void logOut();
    Q_INVOKABLE void clearError();
    // Closes TDLib cleanly (its database must be closed before exit); calls
    // done once it has.
    void close(std::function<void()> done);

    // Chats, people and files, as plain maps for QML.
    QJsonObject chatJson(qint64 id) const { return m_chats.value(id); }
    QJsonObject userJson(qint64 id) const { return m_users.value(id); }
    QJsonObject fileJson(int id) const { return m_files.value(id); }
    QJsonObject supergroupJson(qint64 id) const { return m_supergroups.value(id); }
    QJsonObject basicGroupJson(qint64 id) const { return m_basicGroups.value(id); }
    QJsonObject secretChatJson(int id) const { return m_secretChats.value(id); }
    QList<qint64> chatIds() const { return m_chats.keys(); }

    Q_INVOKABLE QString chatTitle(qint64 chatId) const;
    // private, secret, group, channel, saved
    Q_INVOKABLE QString chatKind(qint64 chatId) const;
    Q_INVOKABLE QString chatStatus(qint64 chatId) const;
    Q_INVOKABLE bool chatMuted(qint64 chatId) const;
    Q_INVOKABLE bool canPost(qint64 chatId) const;
    Q_INVOKABLE bool canSendMedia(qint64 chatId) const;
    Q_INVOKABLE qint64 chatUserId(qint64 chatId) const;
    Q_INVOKABLE QString secretState(qint64 chatId) const;
    Q_INVOKABLE QString senderName(const QJsonObject &sender) const;
    Q_INVOKABLE QString userName(qint64 userId) const;
    // A file:// url once the file is on the phone, empty while it is not;
    // asks TDLib to fetch it if fetch is set.
    Q_INVOKABLE QUrl fileUrl(int fileId, bool fetch = true);
    Q_INVOKABLE void download(int fileId, int priority = 16);
    Q_INVOKABLE void cancelDownload(int fileId);
    Q_INVOKABLE QUrl chatPhoto(qint64 chatId);
    Q_INVOKABLE void startSecretChat(qint64 chatId);
    Q_INVOKABLE void setMuted(qint64 chatId, bool muted);
    Q_INVOKABLE void setPinned(qint64 chatId, bool pinned);
    Q_INVOKABLE void setArchived(qint64 chatId, bool archived);
    Q_INVOKABLE void markRead(qint64 chatId);
    Q_INVOKABLE void joinChat(qint64 chatId);
    Q_INVOKABLE bool isMember(qint64 chatId) const;
    // { pinned, archived } for the chat menu.
    Q_INVOKABLE QVariantMap chatInfo(qint64 chatId) const;
    // The chat with yourself; 0 while TDLib creates it (chatCreated follows).
    Q_INVOKABLE qint64 savedChatId();

    // What a message shows in a list or a notification: its text, or a word
    // for what it carries ("Photo", "Voice message").
    QString preview(const QJsonObject &message) const;

    // Demo mode feeds the same update path with the board's conversation.
    void inject(const QJsonObject &update) { handleUpdate(update); }
    QJsonArray demoHistory(qint64 chatId) const { return m_demoHistory.value(chatId); }

signals:
    void authStateChanged();
    void busyChanged();
    void errorChanged();
    void connectionChanged();
    void unreadChanged();
    void meChanged();
    void archiveChanged();
    void openChatIdChanged();
    void foldersChanged();
    void chatChanged(qint64 chatId);
    void chatPositionChanged(qint64 chatId);
    void fileChanged(int fileId);
    void userChanged(qint64 userId);
    // Every message update, for the open conversation's model.
    void messageUpdate(const QJsonObject &update);
    void notificationsChanged(const QJsonObject &update);
    void typingChanged(qint64 chatId);
    void chatCreated(qint64 chatId);
    void reopened();

public:
    Q_INVOKABLE QString typingText(qint64 chatId) const;

private:
    void handleUpdate(const QJsonObject &u);
    void handleAuth(const QJsonObject &state);
    void sendParameters();
    void request(const QJsonObject &req);
    void setError(const QString &e);
    void setBusy(bool b);
    void storeFile(const QJsonObject &file);
    void scanFiles(const QJsonValue &v);

    Td m_td;
    bool m_demo;
    bool m_testDc = false;
    QString m_authState;
    QString m_codeHint;
    int m_codeLength = 0;
    QString m_passwordHint;
    QString m_phone;
    bool m_busy = false;
    QString m_error;
    QString m_connection = QStringLiteral("connecting");
    int m_unreadMain = 0;
    int m_unreadArchive = 0;
    qint64 m_myId = 0;
    bool m_hasArchive = false;
    qint64 m_openChat = 0;
    QVariantList m_folders;
    std::function<void()> m_closed;
    bool m_reopen = false;

    QHash<qint64, QJsonObject> m_chats;
    QHash<qint64, QJsonObject> m_users;
    QHash<qint64, QJsonObject> m_supergroups;
    QHash<qint64, QJsonObject> m_basicGroups;
    QHash<int, QJsonObject> m_secretChats;
    QHash<int, QJsonObject> m_files;
    QHash<qint64, QJsonArray> m_demoHistory;
    QSet<int> m_fetching;
    // chat id -> user id -> what they are doing (typing, recording)
    QHash<qint64, QHash<qint64, QString>> m_typing;
};
