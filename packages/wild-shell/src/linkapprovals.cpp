#include "linkapprovals.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace {
const QString SERVICE = QStringLiteral("org.wildos.Link");
const QString PATH = QStringLiteral("/org/wildos/Link");
const QString IFACE = QStringLiteral("org.wildos.Link");
// Protocol v1: a request may ask for at most 60 seconds.
const qint64 MAX_MS = 60 * 1000;
} // namespace

LinkApprovals::LinkApprovals(QObject *parent)
    : QObject(parent)
{
    QDBusConnection b = bus();
    b.connect(SERVICE, PATH, IFACE, "ApprovalRequested", this, SLOT(onRequested(QString, QVariantMap)));
    m_clock.setInterval(250);
    connect(&m_clock, &QTimer::timeout, this, &LinkApprovals::tick);
}

QDBusConnection LinkApprovals::bus() const
{
    return qEnvironmentVariable("WILDOS_LINK_BUS") == QLatin1String("session") ? QDBusConnection::sessionBus()
                                                                              : QDBusConnection::systemBus();
}

QString LinkApprovals::field(const char *key) const
{
    return pending() ? m_queue.first().body.value(QLatin1String(key)).toString() : QString();
}

int LinkApprovals::secondsLeft() const
{
    if (!pending()) {
        return 0;
    }
    const qint64 left = m_queue.first().expiresAt - QDateTime::currentMSecsSinceEpoch();
    return left <= 0 ? 0 : int((left + 999) / 1000);
}

void LinkApprovals::onRequested(const QString &reqId, const QVariantMap &request)
{
    const QString device = request.value("from").toString();
    if (reqId.isEmpty()) {
        return;
    }
    for (const Request &r : std::as_const(m_queue)) {
        if (r.reqId == reqId) {
            return;
        }
    }
    // The computer's clock sets the expiry; never let it run past 60 s from
    // now here, whatever it says.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 asked = request.value("expiresAt").toLongLong();
    const qint64 expires = qBound(now, asked > 0 ? asked : now + MAX_MS, now + MAX_MS);
    if (expires <= now) {
        return;
    }
    m_queue.append({reqId, device, request, expires});
    qInfo("wild-shell: approval request %s (%s) from %s", qPrintable(reqId),
          qPrintable(request.value("kind").toString()), qPrintable(device));
    if (m_queue.size() == 1) {
        lookUpName(device);
        m_clock.start();
        emit currentChanged();
        emit secondsLeftChanged();
    }
}

void LinkApprovals::lookUpName(const QString &device)
{
    m_deviceName.clear();
    QDBusMessage msg = QDBusMessage::createMethodCall(SERVICE, PATH, IFACE, "Device");
    msg << device;
    auto *w = new QDBusPendingCallWatcher(bus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, device](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *w;
        if (reply.isValid() && pending() && m_queue.first().device == device) {
            m_deviceName = reply.value().value("name").toString();
            emit currentChanged();
        }
    });
}

void LinkApprovals::approve()
{
    answer(QStringLiteral("approve"));
}

void LinkApprovals::deny()
{
    answer(QStringLiteral("deny"));
}

void LinkApprovals::answer(const QString &decision)
{
    if (!pending() || m_answering) {
        return;
    }
    const QString reqId = m_queue.first().reqId;
    m_answering = true;
    emit currentChanged();
    QDBusMessage msg = QDBusMessage::createMethodCall(SERVICE, PATH, IFACE, "RespondApproval");
    msg << reqId << decision;
    auto *w = new QDBusPendingCallWatcher(bus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, reqId, decision](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        m_answering = false;
        if (w->isError()) {
            qWarning("wild-shell: answering %s failed: %s", qPrintable(reqId), qPrintable(w->error().message()));
            // The daemon no longer holds it (it ran out) or the computer
            // went away.
            drop(reqId, w->error().name().endsWith(QLatin1String(".NotReachable")) ? QStringLiteral("disconnected")
                                                                                    : QStringLiteral("expired"));
            return;
        }
        qInfo("wild-shell: approval %s: %s", qPrintable(reqId), qPrintable(decision));
        drop(reqId, QString());
    });
}

void LinkApprovals::drop(const QString &reqId, const QString &why)
{
    for (int i = 0; i < m_queue.size(); ++i) {
        if (m_queue.at(i).reqId != reqId) {
            continue;
        }
        const bool current = i == 0;
        m_queue.removeAt(i);
        if (!current) {
            return;
        }
        if (!why.isEmpty()) {
            emit ended(why);
        }
        if (pending()) {
            lookUpName(m_queue.first().device);
        } else {
            m_clock.stop();
        }
        emit currentChanged();
        emit secondsLeftChanged();
        return;
    }
}

void LinkApprovals::tick()
{
    // Requests behind the one on screen can run out too.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int i = m_queue.size() - 1; i > 0; --i) {
        if (m_queue.at(i).expiresAt <= now) {
            m_queue.removeAt(i);
        }
    }
    if (pending() && m_queue.first().expiresAt <= now && !m_answering) {
        drop(m_queue.first().reqId, QStringLiteral("expired"));
        return;
    }
    emit secondsLeftChanged();
}
