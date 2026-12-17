#pragma once

#include <QJSValue>
#include <QObject>
#include <QVariantMap>
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

struct Engine;

// The Signal engine (engine/, Rust) as a QML singleton. Commands go in as
// maps; events come back as signals on the GUI thread. Replies to a command
// can be awaited with a JavaScript callback.
class SignalEngine : public QObject
{
    Q_OBJECT
    // starting, setup, linking, code, ready, failed
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString linkUrl READ linkUrl NOTIFY stateChanged)
    Q_PROPERTY(QString account READ account NOTIFY stateChanged)
    Q_PROPERTY(bool primary READ primary NOTIFY stateChanged)
    Q_PROPERTY(bool synced READ synced NOTIFY stateChanged)
    Q_PROPERTY(bool staging READ staging CONSTANT)
    Q_PROPERTY(QVariantMap lastError READ lastError NOTIFY errorChanged)
public:
    explicit SignalEngine(QObject *parent = nullptr);
    ~SignalEngine() override;

    static SignalEngine *instance();

    QString state() const { return m_state; }
    QString linkUrl() const { return m_linkUrl; }
    QString account() const { return m_account; }
    bool primary() const { return m_primary; }
    bool synced() const { return m_synced; }
    bool staging() const { return m_staging; }
    QVariantMap lastError() const { return m_lastError; }

    void start();
    void stop();

    // Sends a command; `done`, if a function, gets the reply map.
    Q_INVOKABLE void command(const QVariantMap &cmd, const QJSValue &done = QJSValue());
    // The same from C++.
    void call(const QVariantMap &cmd, std::function<void(const QVariantMap &)> done = {});

    // A path in the sandbox's private /run (memory only) for a decrypted
    // attachment.
    Q_INVOKABLE QString scratchPath(const QString &name) const;
    Q_INVOKABLE void clearError();
    // Abandons a half-done registration or link: the engine starts over and
    // asks again.
    Q_INVOKABLE void restart();

signals:
    void stateChanged();
    void errorChanged();
    void message(const QVariantMap &message);
    void amended(const QVariantMap &event);
    void typing(const QString &thread, const QString &sender, bool started);
    void expired(const QVariantList &messages);
    void threadsChanged();
    void queueEmpty();

private:
    static void onEvent(void *ctx, const char *json);
    void handle(const QVariantMap &event);
    void setState(const QString &s);

    Engine *m_engine = nullptr;
    bool m_staging = false;
    QString m_state = QStringLiteral("starting");
    QString m_linkUrl;
    QString m_account;
    bool m_primary = false;
    bool m_synced = false;
    QVariantMap m_lastError;
    int m_nextReq = 1;
    QHash<int, std::function<void(const QVariantMap &)>> m_pending;
};
