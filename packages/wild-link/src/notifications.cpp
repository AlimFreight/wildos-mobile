#include "modules.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusReply>
#include <QJsonArray>
#include <QRegularExpression>

namespace {
const QString SHELL = QStringLiteral("org.freedesktop.Notifications");
const QString LISTENER_PATH = QStringLiteral("/org/wildos/Shell/Notifications");
const QString LISTENER = QStringLiteral("org.wildos.Shell.Notifications");
// The agent's own notifications (a file arrived, ringing) stay on the phone.
const QString OWN_ID = QStringLiteral("org.wildos.Link");

QVariantList maps(const QVariant &v)
{
    QVariantList out;
    const QDBusArgument arg = v.value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd()) {
        QVariantMap m;
        arg >> m;
        out.append(m);
    }
    arg.endArray();
    return out;
}
} // namespace

bool looksLikeCode(const QString &text)
{
    static const QRegularExpression digits(QStringLiteral("(?<![\\d+])\\d{4,8}(?!\\d)"));
    static const QRegularExpression words(QStringLiteral("\\b(code|passcode|otp|pin|verification|verify|one[- ]time|2fa|login|sign[- ]in|security)\\b"),
                                          QRegularExpression::CaseInsensitiveOption);
    return digits.match(text).hasMatch() && words.match(text).hasMatch();
}

uint notify(const QString &summary, const QString &body, const QStringList &actions, uint replaces)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(SHELL, "/org/freedesktop/Notifications", SHELL, "Notify");
    msg << QStringLiteral("Phone link") << replaces << QString() << summary << body << actions
        << QVariantMap{{"desktop-entry", OWN_ID}} << -1;
    const QDBusReply<uint> reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000);
    return reply.isValid() ? reply.value() : 0;
}

Notifications::Notifications(Agent *agent)
    : Module(agent)
{
    QDBusConnection::sessionBus().connect(SHELL, LISTENER_PATH, LISTENER, "Posted", this, SLOT(onPosted(QVariantMap)));
    QDBusConnection::sessionBus().connect(SHELL, LISTENER_PATH, LISTENER, "Removed", this, SLOT(onRemoved(uint)));
}

QStringList Notifications::types() const
{
    return {QStringLiteral("kdeconnect.notification.request"), QStringLiteral("kdeconnect.notification.reply"),
            QStringLiteral("kdeconnect.notification.action")};
}

void Notifications::subscribe()
{
    const QDBusMessage reply = QDBusConnection::sessionBus().call(
        QDBusMessage::createMethodCall(SHELL, LISTENER_PATH, LISTENER, "Subscribe"), QDBus::Block, 3000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        qWarning("wild-link-agent: the shell will not share notifications: %s", qPrintable(reply.errorMessage()));
        return;
    }
    m_shown.clear();
    for (const QVariant &v : maps(reply.arguments().first())) {
        const QVariantMap n = v.toMap();
        m_shown.insert(n.value("id").toUInt(), n);
    }
}

void Notifications::connected()
{
    subscribe();
    for (const QVariantMap &n : std::as_const(m_shown)) {
        if (mirrored(n)) {
            agent()->send("kdeconnect.notification", packet(n));
        }
    }
}

QJsonObject Notifications::packet(const QVariantMap &n) const
{
    const QString id = QString::number(n.value("id").toUInt());
    const QString title = n.value("summary").toString();
    const QString text = n.value("body").toString();
    QJsonObject p{{"id", id}, {"appName", n.value("appName").toString()}, {"title", title}, {"text", text},
                  {"ticker", text.isEmpty() ? title : title + QStringLiteral(": ") + text},
                  {"time", QString::number(n.value("time").toLongLong())}, {"isClearable", true},
                  {"silent", n.value("silent").toBool()}};
    // Every action but the default one (the tap) and the inline reply is a
    // button on the computer, by its label.
    const QStringList actions = n.value("actions").toStringList();
    QJsonArray labels;
    for (int i = 0; i + 1 < actions.size(); i += 2) {
        if (actions.at(i) != QLatin1String("default") && actions.at(i) != QLatin1String("inline-reply")) {
            labels.append(actions.at(i + 1));
        }
    }
    if (!labels.isEmpty()) {
        p.insert("actions", labels);
    }
    if (n.value("canReply").toBool()) {
        p.insert("requestReplyId", id);
    }
    // Proposed addition (docs/phone-link.md): the computer keeps a code
    // hidden until asked, as it does for texts.
    if (looksLikeCode(title + QLatin1Char(' ') + text)) {
        p.insert("sensitive", true);
    }
    return p;
}

// While Texts is on, the texts arrive as texts; their Messages
// notifications would pop up a second time (Protocol v1, Texts).
bool Notifications::mirrored(const QVariantMap &n) const
{
    const QString app = n.value("desktopEntry").toString();
    return app != OWN_ID && !(app == QLatin1String("org.wildos.Messages") && agent()->featureOn(QStringLiteral("sms")));
}

void Notifications::onPosted(const QVariantMap &n)
{
    const uint id = n.value("id").toUInt();
    m_shown.insert(id, n);
    if (mirrored(n) && agent()->featureOn(feature())) {
        agent()->send("kdeconnect.notification", packet(n));
    }
}

void Notifications::onRemoved(uint id)
{
    const QVariantMap n = m_shown.take(id);
    if (!n.isEmpty() && mirrored(n) && agent()->featureOn(feature())) {
        agent()->send("kdeconnect.notification", {{"id", QString::number(id)}, {"isCancel", true}});
    }
}

void Notifications::received(qint64, const QString &type, const QJsonObject &body)
{
    auto call = [](const char *method, const QVariantList &args) {
        QDBusMessage msg = QDBusMessage::createMethodCall(SHELL, LISTENER_PATH, LISTENER, QLatin1String(method));
        msg.setArguments(args);
        QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
    };
    if (type == QLatin1String("kdeconnect.notification.request")) {
        if (body.contains("cancel")) {
            call("Dismiss", {body.value("cancel").toString().toUInt()});
        } else if (body.value("request").toBool()) {
            connected();
        }
    } else if (type == QLatin1String("kdeconnect.notification.reply")) {
        call("Reply", {body.value("requestReplyId").toString().toUInt(), body.value("message").toString()});
    } else if (type == QLatin1String("kdeconnect.notification.action")) {
        const uint id = body.value("key").toString().toUInt();
        const QStringList actions = m_shown.value(id).value("actions").toStringList();
        const QString label = body.value("action").toString();
        for (int i = 0; i + 1 < actions.size(); i += 2) {
            if (actions.at(i + 1) == label) {
                call("Invoke", {id, actions.at(i)});
                return;
            }
        }
    }
}
