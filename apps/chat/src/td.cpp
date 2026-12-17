#include "td.h"

#include <QJsonDocument>
#include <QMetaObject>

#include <td/telegram/td_json_client.h>

Td::Td(QObject *parent)
    : QObject(parent)
{
}

Td::~Td() = default;

void Td::start()
{
    if (m_thread) {
        // After a log out TDLib wants a new instance; the receiving thread
        // serves every instance.
        m_clientId = td_create_client_id();
        return;
    }
    // TDLib's own log goes to stderr, errors only: the journal is not the
    // place for message text, and TDLib logs some at higher levels.
    execute({{"@type", "setLogVerbosityLevel"}, {"new_verbosity_level", 1}});
    m_clientId = td_create_client_id();
    // td_receive is woken by TDLib itself whenever there is something to
    // deliver, so a long timeout costs no wakeups while the app is idle.
    m_thread = QThread::create([this] {
        for (;;) {
            const char *result = td_receive(3600.0);
            if (!result) {
                continue;
            }
            const QByteArray json(result);
            QMetaObject::invokeMethod(this, [this, json] { deliver(json); }, Qt::QueuedConnection);
        }
    });
    m_thread->setObjectName("td-receive");
    m_thread->start();
}

void Td::send(QJsonObject request, Callback done)
{
    if (!m_clientId) {
        if (done) {
            done({{"@type", "error"}, {"code", 503}, {"message", "TDLib is not running"}});
        }
        return;
    }
    if (done) {
        const qint64 extra = m_nextExtra++;
        m_pending.emplace(extra, std::move(done));
        request.insert("@extra", extra);
    }
    td_send(m_clientId, QJsonDocument(request).toJson(QJsonDocument::Compact).constData());
}

QJsonObject Td::execute(const QJsonObject &request)
{
    const char *r = td_execute(QJsonDocument(request).toJson(QJsonDocument::Compact).constData());
    return r ? QJsonDocument::fromJson(r).object() : QJsonObject{};
}

void Td::deliver(const QByteArray &json)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    if (o.contains("@extra")) {
        const qint64 extra = o.value("@extra").toInteger();
        auto it = m_pending.find(extra);
        if (it != m_pending.end()) {
            Callback cb = std::move(it->second);
            m_pending.erase(it);
            cb(o);
        }
        return;
    }
    emit update(o);
}
