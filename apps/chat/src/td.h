#pragma once

// One TDLib client, spoken to in TDLib's JSON form. Requests go out from
// any thread; responses and updates come back on the object's thread in the
// order TDLib produced them, which TDLib requires.

#include <QJsonObject>
#include <QObject>
#include <QThread>

#include <functional>
#include <unordered_map>

class Td : public QObject
{
    Q_OBJECT
public:
    using Callback = std::function<void(const QJsonObject &)>;

    explicit Td(QObject *parent = nullptr);
    ~Td() override;

    // Starts the receiving thread and a TDLib instance. Without start() (demo
    // mode, no credentials) send() answers every request with an error.
    void start();
    bool started() const { return m_clientId != 0; }

    // Sends a request; done gets the answer (an "error" object on failure).
    void send(QJsonObject request, Callback done = {});
    // Requests TDLib allows synchronously (setLogVerbosityLevel and friends).
    static QJsonObject execute(const QJsonObject &request);

signals:
    void update(const QJsonObject &update);

private:
    void deliver(const QByteArray &json);

    int m_clientId = 0;
    qint64 m_nextExtra = 1;
    std::unordered_map<qint64, Callback> m_pending;
    QThread *m_thread = nullptr;
};
