#pragma once

// The open conversation: its messages newest first (the list grows upward
// from the composer), kept current from TDLib's updates, and every action on
// it: send, reply, edit, delete, react, attach.

#include <QAbstractListModel>
#include <QJsonObject>
#include <QVariantList>

class Telegram;

class MessageModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(qint64 chatId READ chatId WRITE setChatId NOTIFY chatIdChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool atStart READ atStart NOTIFY loadingChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    // A channel's sponsored message (Telegram's API terms 3.3), or empty.
    Q_PROPERTY(QVariantMap sponsored READ sponsored NOTIFY sponsoredChanged)
public:
    enum Role {
        MessageIdRole = Qt::UserRole + 1,
        OutgoingRole,
        KindRole,
        TextRole,
        StampRole,
        TimeRole,
        SenderRole,
        SenderToneRole,
        EditedRole,
        StateRole,
        ReplyIdRole,
        ReplyNameRole,
        ReplyTextRole,
        ReactionsRole,
        MediaUrlRole,
        ThumbUrlRole,
        MediaWidthRole,
        MediaHeightRole,
        DurationRole,
        FileIdRole,
        FileNameRole,
        FileSizeRole,
        FileUrlRole,
        ProgressRole,
        WaveformRole,
        ListenedRole,
        GroupedRole,
    };

    explicit MessageModel(QObject *parent = nullptr);
    static void setTelegram(Telegram *t) { s_tg = t; }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    qint64 chatId() const { return m_chatId; }
    void setChatId(qint64 id);
    bool loading() const { return m_loading; }
    bool atStart() const { return m_atStart; }
    QVariantMap sponsored() const;

    Q_INVOKABLE void loadOlder();
    Q_INVOKABLE void sendText(const QString &text, qint64 replyTo);
    Q_INVOKABLE void edit(qint64 messageId, const QString &text);
    Q_INVOKABLE void remove(qint64 messageId, bool forEveryone);
    Q_INVOKABLE void react(qint64 messageId, const QString &emoji);
    Q_INVOKABLE void sendMedia(const QString &path, const QString &caption, qint64 replyTo);
    Q_INVOKABLE void sendVoice(const QString &path, int seconds, const QString &waveform, qint64 replyTo);
    Q_INVOKABLE void sendLocation(double latitude, double longitude, double accuracy);
    Q_INVOKABLE void retry(qint64 messageId);
    // Marks what is on screen as read, as Telegram's terms require clients
    // to report views and reads truthfully.
    Q_INVOKABLE void viewed(const QVariantList &messageIds);
    Q_INVOKABLE void listened(qint64 messageId);
    Q_INVOKABLE void openSponsor(qint64 messageId);
    // What can be done with a message: answers through propertiesReady.
    Q_INVOKABLE void askProperties(qint64 messageId);
    Q_INVOKABLE QString plainText(qint64 messageId) const;
    Q_INVOKABLE int rowOf(qint64 messageId) const;
    Q_INVOKABLE void typing(bool recordingVoice = false);

signals:
    void chatIdChanged();
    void loadingChanged();
    void countChanged();
    void sponsoredChanged();
    void propertiesReady(qint64 messageId, const QVariantMap &properties);
    void failed(const QString &message);
    void sent();

private:
    void onUpdate(const QJsonObject &u);
    void append(const QJsonArray &olderMessages);
    void insertNew(const QJsonObject &m);
    void replace(qint64 oldId, const QJsonObject &m);
    void changed(int row);
    void fetchSponsored();
    void send(const QJsonObject &content, qint64 replyTo);
    int find(qint64 id) const;
    QJsonObject mediaFile(const QJsonObject &content, int *width = nullptr, int *height = nullptr) const;
    QJsonObject attachmentFile(const QJsonObject &content) const;
    QString richText(const QJsonObject &formatted) const;
    QJsonObject fakeMessage(const QJsonObject &content, qint64 replyTo);

    static Telegram *s_tg;
    qint64 m_chatId = 0;
    QList<QJsonObject> m_messages;
    QJsonObject m_sponsored;
    bool m_loading = false;
    bool m_atStart = false;
    int m_serial = 0;
    qint64 m_nextFakeId = 1000000;
};
