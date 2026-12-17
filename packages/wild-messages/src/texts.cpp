#include "texts.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QSqlQuery>
#include <QTimer>

static const char *kSmsIface = "org.freedesktop.ModemManager1.Sms";
static const int kSendTimeoutMs = 5 * 60 * 1000;

// MMSmsState
enum { SmsUnknown = 0, SmsStored, SmsReceiving, SmsReceived, SmsSending, SmsSent };

Texts::Texts(Modem *modem, Store *store, bool demo, QObject *parent)
    : QObject(parent)
    , m_modem(modem)
    , m_store(store)
    , m_demo(demo)
{
    if (m_demo) {
        // The Conversation board shows Sam typing.
        m_typing = m_store->threadFor("+447700900001");
        return;
    }
    connect(m_modem, &Modem::modemChanged, this, &Texts::watchMessaging);
    watchMessaging();
}

void Texts::watchMessaging()
{
    auto bus = QDBusConnection::systemBus();
    if (!m_messagingPath.isEmpty()) {
        bus.disconnect(Modem::Service, m_messagingPath, Modem::MessagingIface, "Added",
                       this, SLOT(onAdded(QDBusObjectPath,bool)));
    }
    m_messagingPath = m_modem->path();
    if (m_messagingPath.isEmpty()) {
        return;
    }
    bus.connect(Modem::Service, m_messagingPath, Modem::MessagingIface, "Added",
                this, SLOT(onAdded(QDBusObjectPath,bool)));
    // Anything that arrived while we were not running.
    const QDBusReply<QList<QDBusObjectPath>> reply = bus.call(
        QDBusMessage::createMethodCall(Modem::Service, m_messagingPath, Modem::MessagingIface, "List"),
        QDBus::Block, 5000);
    if (reply.isValid()) {
        for (const QDBusObjectPath &p : reply.value()) take(p.path());
    }
}

void Texts::onAdded(const QDBusObjectPath &path, bool received)
{
    if (received) take(path.path());
}

void Texts::take(const QString &smsPath)
{
    if (m_taken.contains(smsPath)) return;
    const QVariantMap p = Modem::properties(smsPath, kSmsIface);
    const int state = p.value("State").toInt();
    if (state == SmsReceiving) {
        // Long texts arrive in parts; look again once the rest is in.
        QTimer::singleShot(1500, this, [this, smsPath] { take(smsPath); });
        return;
    }
    if (state != SmsReceived) return;
    m_taken.insert(smsPath);
    const QString number = p.value("Number").toString();
    const QString text = p.value("Text").toString();
    QDateTime when = QDateTime::fromString(p.value("Timestamp").toString(), Qt::ISODate);
    if (!when.isValid()) when = QDateTime::currentDateTime();
    const int thread = m_store->threadFor(number);
    if (m_store->addMessage(thread, false, text, when.toLocalTime(), "received") < 0) {
        m_taken.remove(smsPath);
        return;
    }
    auto msg = QDBusMessage::createMethodCall(Modem::Service, m_messagingPath, Modem::MessagingIface, "Delete");
    msg << QDBusObjectPath(smsPath);
    QDBusConnection::systemBus().call(msg, QDBus::NoBlock);
    emit received(thread, m_store->name(thread), text);
}

bool Texts::send(int thread, const QString &text)
{
    const QString body = text.trimmed();
    if (body.isEmpty() || thread < 0) return false;
    if (m_demo) {
        m_store->addMessage(thread, true, body, QDateTime::currentDateTime(), "sent");
        // The prototype's reply: dots after 0.7 s, an answer 1.4 s later.
        m_typing = -1;
        emit typingChanged();
        QTimer::singleShot(700, this, [this, thread] {
            m_typing = thread;
            emit typingChanged();
            QTimer::singleShot(1400, this, [this, thread] {
                m_typing = -1;
                emit typingChanged();
                const QString reply = tr("Sounds good");
                m_store->addMessage(thread, false, reply, QDateTime::currentDateTime(), "received");
                emit received(thread, m_store->name(thread), reply);
            });
        });
        return true;
    }
    if (!m_modem->ready()) return false;
    const int id = m_store->addMessage(thread, true, body, QDateTime::currentDateTime(), "sending");
    if (id >= 0) sendThroughModem(id, m_store->number(thread), body);
    return id >= 0;
}

void Texts::retry(int messageId)
{
    QSqlQuery q(m_store->db());
    q.prepare("SELECT m.body, t.number FROM messages m JOIN threads t ON t.id = m.thread WHERE m.id = ? AND m.state = 'failed'");
    q.addBindValue(messageId);
    if (!q.exec() || !q.next() || !m_modem->ready()) return;
    m_store->setState(messageId, "sending");
    sendThroughModem(messageId, q.value(1).toString(), q.value(0).toString());
}

void Texts::sendThroughModem(int messageId, const QString &number, const QString &text)
{
    auto bus = QDBusConnection::systemBus();
    auto create = QDBusMessage::createMethodCall(Modem::Service, m_messagingPath, Modem::MessagingIface, "Create");
    create << QVariantMap{{"number", number}, {"text", text}};
    const QDBusReply<QDBusObjectPath> made = bus.call(create, QDBus::Block, 10000);
    if (!made.isValid()) {
        m_store->setState(messageId, "failed");
        return;
    }
    const QString smsPath = made.value().path();
    // ModemManager answers Send only when the network has taken the text or
    // turned it down, which with a weak signal takes minutes (2.5 on the 6T
    // when its radio dropped). Waiting less marked texts failed that could
    // still go out, and a retry then sent them twice.
    auto *watch = new QDBusPendingCallWatcher(
        bus.asyncCall(QDBusMessage::createMethodCall(Modem::Service, smsPath, kSmsIface, "Send"), kSendTimeoutMs), this);
    connect(watch, &QDBusPendingCallWatcher::finished, this, [this, watch, messageId, smsPath] {
        bool sent = !watch->isError();
        if (!sent && watch->error().type() == QDBusError::NoReply) {
            // Gave up waiting: the modem's own word on the text decides.
            auto get = QDBusMessage::createMethodCall(Modem::Service, smsPath, "org.freedesktop.DBus.Properties", "Get");
            get << QString::fromLatin1(kSmsIface) << QStringLiteral("State");
            const QDBusReply<QDBusVariant> state = QDBusConnection::systemBus().call(get, QDBus::Block, 5000);
            sent = state.isValid() && state.value().variant().toInt() == SmsSent;
        }
        m_store->setState(messageId, sent ? "sent" : "failed");
        auto del = QDBusMessage::createMethodCall(Modem::Service, m_messagingPath, Modem::MessagingIface, "Delete");
        del << QDBusObjectPath(smsPath);
        QDBusConnection::systemBus().call(del, QDBus::NoBlock);
        watch->deleteLater();
    });
}
