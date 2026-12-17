// Conversations kept on the phone, in SQLite at
// ~/.local/share/wildos/messages/messages.db. Photos' share sheet reads the
// threads table (number, name, updated) to offer recent people.
#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QJsonObject>
#include <QSqlDatabase>

class Store : public QObject
{
    Q_OBJECT
public:
    // demo keeps everything in memory, seeded with the prototype's threads.
    explicit Store(bool demo, QObject *parent = nullptr);

    static Store *instance() { return s_instance; }
    QSqlDatabase db() const { return QSqlDatabase::database("messages"); }

    Q_INVOKABLE int threadFor(const QString &number);
    Q_INVOKABLE QString name(int thread) const;
    Q_INVOKABLE QString number(int thread) const;
    Q_INVOKABLE void markRead(int thread);
    Q_INVOKABLE void deleteThread(int thread);

    int addMessage(int thread, bool outgoing, const QString &body, const QDateTime &time, const QString &state);
    void setState(int message, const QString &state);

    // "now", "08:12", "Yesterday", "Monday", "3 Nov".
    static QString shortTime(const QDateTime &t);

    // For the phone link (org.wildos.Messages Conversations, Thread and
    // TextAdded): messages as KDE Connect's SMS plugin sends them, JSON.
    // A one-time code carries "sensitive": true, so the computer keeps it
    // hidden until asked.
    QJsonObject linkMessage(int message) const;
    QString linkConversations() const;
    QString linkThread(int thread, qint64 beforeMs, int count) const;
    static bool looksLikeCode(const QString &text);

signals:
    void threadsChanged();
    void messagesChanged(int thread);
    void messageAdded(int message);

private:
    void seedDemo();
    static inline Store *s_instance = nullptr;
};

class ThreadModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
public:
    enum Roles { IdRole = Qt::UserRole + 1, NameRole, NumberRole, LastRole, TimeRole, UnreadRole };
    explicit ThreadModel(Store *store, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    QString filter() const { return m_filter; }
    void setFilter(const QString &f);

signals:
    void countChanged();
    void filterChanged();

private:
    void reload();
    struct Row { int id; QString name, number, last; QDateTime time; int unread; };
    Store *m_store;
    QList<Row> m_rows;
    QString m_filter;
};

class MessageModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int thread READ thread WRITE setThread NOTIFY threadChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
public:
    enum Roles { BodyRole = Qt::UserRole + 1, OutgoingRole, StateRole, StampRole, IdRole };
    explicit MessageModel(QObject *parent = nullptr);
    int thread() const { return m_thread; }
    void setThread(int t);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void threadChanged();
    void countChanged();

private:
    void reload();
    struct Row { int id; QString body; bool outgoing; QString state; QDateTime time; QString stamp; };
    Store *m_store = nullptr;
    int m_thread = -1;
    QList<Row> m_rows;
};
