#pragma once

// One of TDLib's chat lists (main or archive) in its order, pinned chats
// first, or the results of a search across chats.

#include <QAbstractListModel>
#include <QTimer>

class Telegram;

class ChatListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool archive READ archive WRITE setArchive NOTIFY archiveChanged)
    // A chat folder's id, or 0 for every chat.
    Q_PROPERTY(int folderId READ folderId WRITE setFolderId NOTIFY folderIdChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)
public:
    enum Role {
        ChatIdRole = Qt::UserRole + 1,
        TitleRole,
        LastRole,
        TimeRole,
        UnreadRole,
        MentionsRole,
        PinnedRole,
        MutedRole,
        KindRole,
        PhotoRole,
        OutgoingRole,
        ReadRole,
        TypingRole,
        DraftRole,
        SenderRole,
    };

    explicit ChatListModel(QObject *parent = nullptr);
    static void setTelegram(Telegram *t) { s_tg = t; }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool archive() const { return m_archive; }
    void setArchive(bool a);
    int folderId() const { return m_folder; }
    void setFolderId(int f);
    QString query() const { return m_query; }
    void setQuery(const QString &q);
    bool searching() const { return m_searching; }

    Q_INVOKABLE void loadMore();

signals:
    void archiveChanged();
    void folderIdChanged();
    void queryChanged();
    void countChanged();
    void searchingChanged();

private:
    void rebuild();
    void search();
    qint64 order(qint64 chatId, bool *pinned = nullptr) const;
    QString timeText(qint64 secs) const;

    static Telegram *s_tg;
    bool m_archive = false;
    int m_folder = 0;
    QJsonObject listObject() const;
    QString m_query;
    bool m_searching = false;
    QList<qint64> m_ids;
    QList<qint64> m_results;
    QTimer m_rebuild;
    QTimer m_searchDelay;
    int m_searchSerial = 0;
};
