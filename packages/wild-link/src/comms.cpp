#include "clipboard.h"
#include "modules.h"

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>

#include <unistd.h>

namespace {
const QString MESSAGES = QStringLiteral("org.wildos.Messages");
const QString MESSAGES_PATH = QStringLiteral("/org/wildos/Messages");
const QString PHONE = QStringLiteral("org.wildos.Phone");
const QString PHONE_PATH = QStringLiteral("/org/wildos/Phone");

QJsonArray parseArray(const QString &json)
{
    return QJsonDocument::fromJson(json.toUtf8()).array();
}

QString uniquePath(const QString &dir, const QString &name)
{
    const QFileInfo fi(name);
    QString candidate = dir + "/" + name;
    for (int n = 2; QFile::exists(candidate); n++) {
        candidate = fi.suffix().isEmpty() ? QStringLiteral("%1/%2 (%3)").arg(dir, fi.completeBaseName()).arg(n)
                                          : QStringLiteral("%1/%2 (%3).%4").arg(dir, fi.completeBaseName()).arg(n).arg(fi.suffix());
    }
    return candidate;
}
} // namespace

SharedClipboard::SharedClipboard(Agent *agent, Clipboard *clipboard)
    : Module(agent)
    , m_clipboard(clipboard)
{
    connect(clipboard, &Clipboard::copied, this, [this](const QString &text, bool secret, bool code) {
        // A password manager's copy stays on the phone. A code the person
        // copied goes as sensitive, and the computer clears it after 30
        // seconds (Protocol v1).
        if (secret || !Module::agent()->featureOn(feature())) {
            return;
        }
        QJsonObject body{{"content", text}};
        if (code) {
            body.insert("sensitive", true);
        }
        Module::agent()->send("kdeconnect.clipboard", body);
    });
}

QStringList SharedClipboard::types() const
{
    return {QStringLiteral("kdeconnect.clipboard"), QStringLiteral("kdeconnect.clipboard.connect")};
}

void SharedClipboard::connected()
{
    if (!m_clipboard->text().isEmpty() && !m_clipboard->sensitive()) {
        agent()->send("kdeconnect.clipboard.connect",
                      {{"content", m_clipboard->text()}, {"timestamp", QDateTime::currentMSecsSinceEpoch()}});
    }
}

void SharedClipboard::received(qint64, const QString &, const QJsonObject &body)
{
    const QString text = body.value("content").toString();
    // A sensitive item comes only after the person tapped Copy on the
    // computer, and goes again after 30 seconds.
    m_clipboard->set(text, body.value("sensitive").toBool() || looksLikeCode(text));
}

Share::Share(Agent *agent)
    : Module(agent)
{
    QDBusConnection::sessionBus().connect("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                                          "org.freedesktop.Notifications", "ActionInvoked", this,
                                          SLOT(onAction(uint, QString)));
}

QStringList Share::types() const
{
    return {QStringLiteral("kdeconnect.share.request"), QStringLiteral("wildos.files.browse"),
            QStringLiteral("wildos.files.fetch")};
}

void Share::received(qint64 id, const QString &type, const QJsonObject &body)
{
    if (type == QLatin1String("wildos.files.browse") || type == QLatin1String("wildos.files.fetch")) {
        browse(type, body);
        return;
    }
    if (body.contains("filename")) {
        receiveFile(id, body);
        return;
    }
    // A link or text is offered, never opened by itself.
    const QString url = body.value("url").toString();
    const QString text = body.value("text").toString();
    if (!url.isEmpty() && (url.startsWith(QLatin1String("https://")) || url.startsWith(QLatin1String("http://")))) {
        const uint n = notify(QObject::tr("Link from %1").arg(agent()->deviceName()), url, {"open", QObject::tr("Open")});
        m_opens.insert(n, url);
    } else if (!text.isEmpty()) {
        notify(QObject::tr("From %1").arg(agent()->deviceName()), text);
    }
}

void Share::receiveFile(qint64 id, const QJsonObject &body)
{
    const QString name = QFileInfo(body.value("filename").toString()).fileName();
    if (name.isEmpty()) {
        return;
    }
    // Downloads, under that name, never over a file already there.
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    QDir().mkpath(dir);
    const QString path = uniquePath(dir, name);
    QFile out(path);
    bool ok = out.open(QIODevice::WriteOnly) && agent()->fetchPayload(id, out.handle());
    out.close();
    if (!ok) {
        QFile::remove(path);
        notify(QObject::tr("A file from %1 did not arrive").arg(agent()->deviceName()), name);
        return;
    }
    if (body.contains("lastModified")) {
        QFile f(path);
        if (f.open(QIODevice::ReadWrite)) {
            f.setFileTime(QDateTime::fromMSecsSinceEpoch(qint64(body.value("lastModified").toDouble())), QFileDevice::FileModificationTime);
        }
    }
    const uint n = notify(QObject::tr("From %1").arg(agent()->deviceName()), QFileInfo(path).fileName(),
                          {"open", QObject::tr("Open")});
    m_opens.insert(n, path);
}

void Share::onAction(uint id, const QString &action)
{
    const QString target = m_opens.take(id);
    if (action == QLatin1String("open") && !target.isEmpty()) {
        QProcess::startDetached("gio", {"open", target});
    }
}

// What the phone shares: its home folder, with nothing hidden (no
// settings, keys or app data). "/" is its top. Returns the real path, or
// empty with why set to missing or denied.
QString Share::confined(const QString &path, QString *why) const
{
    const QString home = QDir::homePath();
    const QString clean = QDir::cleanPath(home + "/" + path);
    *why = QStringLiteral("denied");
    if (clean != home && !clean.startsWith(home + "/")) {
        return {};
    }
    for (const QString &part : clean.mid(home.size()).split('/', Qt::SkipEmptyParts)) {
        if (part.startsWith('.')) {
            return {};
        }
    }
    if (!QFileInfo::exists(clean)) {
        *why = QStringLiteral("missing");
        return {};
    }
    // A link that leads out of home is refused too.
    const QString real = QFileInfo(clean).canonicalFilePath();
    return real == home || real.startsWith(home + "/") ? real : QString();
}

// wildos.files.browse {path} -> wildos.files.listing; wildos.files.fetch
// {path} -> wildos.files.file with the file as payload (Protocol v1).
void Share::browse(const QString &type, const QJsonObject &body)
{
    const QString asked = body.value("path").toString("/");
    QString why;
    const QString path = confined(asked, &why);
    const QFileInfo info(path);
    if (type == QLatin1String("wildos.files.fetch")) {
        if (path.isEmpty() || !info.isFile()) {
            agent()->send("wildos.files.file", {{"path", asked}, {"error", path.isEmpty() ? why : QStringLiteral("denied")}});
            return;
        }
        agent()->sendFile("wildos.files.file", {{"path", asked}, {"size", info.size()}}, path);
        return;
    }
    if (path.isEmpty() || !info.isDir()) {
        agent()->send("wildos.files.listing", {{"path", asked}, {"error", path.isEmpty() ? why : QStringLiteral("missing")}});
        return;
    }
    QJsonArray entries;
    const QDir dir(path);
    for (const QFileInfo &f : dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::Name | QDir::IgnoreCase)) {
        entries.append(QJsonObject{{"name", f.fileName()}, {"dir", f.isDir()}, {"size", f.isDir() ? 0 : f.size()},
                                   {"mtime", f.lastModified().toMSecsSinceEpoch()}});
    }
    agent()->send("wildos.files.listing", {{"path", asked}, {"entries", entries}});
}

Texts::Texts(Agent *agent)
    : Module(agent)
{
    QDBusConnection::sessionBus().connect(MESSAGES, MESSAGES_PATH, MESSAGES, "TextAdded", this, SLOT(onTextAdded(QString)));
}

QStringList Texts::types() const
{
    return {QStringLiteral("kdeconnect.sms.request"), QStringLiteral("kdeconnect.sms.request_conversations"),
            QStringLiteral("kdeconnect.sms.request_conversation")};
}

void Texts::received(qint64, const QString &type, const QJsonObject &body)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (type == QLatin1String("kdeconnect.sms.request")) {
        QStringList numbers;
        for (const QJsonValue &a : body.value("addresses").toArray()) {
            numbers << a.toObject().value("address").toString();
        }
        if (numbers.isEmpty() && body.contains("phoneNumber")) {
            numbers << body.value("phoneNumber").toString();
        }
        const QString text = body.value("messageBody").toString();
        for (const QString &number : std::as_const(numbers)) {
            QDBusMessage msg = QDBusMessage::createMethodCall(MESSAGES, MESSAGES_PATH, MESSAGES, "SendText");
            msg << number << text;
            bus.call(msg, QDBus::NoBlock);
        }
        return;
    }
    QDBusMessage msg;
    if (type == QLatin1String("kdeconnect.sms.request_conversations")) {
        msg = QDBusMessage::createMethodCall(MESSAGES, MESSAGES_PATH, MESSAGES, "Conversations");
    } else {
        msg = QDBusMessage::createMethodCall(MESSAGES, MESSAGES_PATH, MESSAGES, "Thread");
        msg << int(body.value("threadID").toDouble()) << qlonglong(body.value("rangeStartTimestamp").toDouble(0))
            << int(body.value("numberToRequest").toInt(50));
    }
    const QDBusReply<QString> reply = bus.call(msg, QDBus::Block, 5000);
    if (reply.isValid()) {
        agent()->send("kdeconnect.sms.messages", {{"messages", parseArray(reply.value())}});
    }
}

// Protocol v1: each new incoming text, by itself.
void Texts::onTextAdded(const QString &json)
{
    QJsonObject m = QJsonDocument::fromJson(json.toUtf8()).object();
    if (!agent()->featureOn(feature()) || m.value("type").toInt() != 1) {
        return;
    }
    m.insert("read", false);
    agent()->send("kdeconnect.sms.messages", {{"messages", QJsonArray{m}}});
}

Telephony::Telephony(Agent *agent)
    : Module(agent)
{
    QDBusConnection::sessionBus().connect(PHONE, PHONE_PATH, PHONE, "CallChanged", this,
                                          SLOT(onCallChanged(QString, QString, QString)));
}

void Telephony::connected()
{
    const QDBusMessage reply = QDBusConnection::sessionBus().call(
        QDBusMessage::createMethodCall(PHONE, PHONE_PATH, PHONE, "CallState"), QDBus::Block, 2000);
    if (reply.type() == QDBusMessage::ReplyMessage && reply.arguments().size() == 3) {
        onCallChanged(reply.arguments().at(0).toString(), reply.arguments().at(1).toString(), reply.arguments().at(2).toString());
    }
}

void Telephony::onCallChanged(const QString &state, const QString &number, const QString &name)
{
    const QString was = m_state;
    m_state = state;
    if (!number.isEmpty()) {
        m_number = number;
        m_name = name;
    }
    if (state == was) {
        return;
    }
    // A call gets its id when it starts; the computer matches every later
    // event and its answer on it.
    if ((was.isEmpty() || was == QLatin1String("ended")) && !state.isEmpty() && state != QLatin1String("ended")) {
        m_callId = QString::number(QDateTime::currentMSecsSinceEpoch());
    }
    if (!agent()->featureOn(feature())) {
        return;
    }
    QJsonObject body{{"callId", m_callId}, {"phoneNumber", m_number}};
    if (!m_name.isEmpty()) {
        body.insert("contactName", m_name);
    }
    if (state == QLatin1String("incoming")) {
        body.insert("event", "ringing");
    } else if (state == QLatin1String("active") || state == QLatin1String("dialing") || state == QLatin1String("ringing")) {
        body.insert("event", "talking");
    } else if ((state.isEmpty() || state == QLatin1String("ended")) && !was.isEmpty() && was != QLatin1String("ended")) {
        if (was == QLatin1String("incoming")) {
            // The computer stops ringing, then shows it missed.
            QJsonObject cancel = body;
            cancel.insert("event", "ringing");
            cancel.insert("isCancel", true);
            agent()->send("kdeconnect.telephony", cancel);
            body.insert("event", "missedCall");
        } else {
            body.insert("event", "talking");
            body.insert("isCancel", true);
        }
        m_number.clear();
        m_name.clear();
    } else {
        return;
    }
    agent()->send("kdeconnect.telephony", body);
    if (body.value("event") == QLatin1String("missedCall") || body.value("isCancel").toBool()) {
        m_callId.clear();
    }
}

void Telephony::received(qint64, const QString &, const QJsonObject &body)
{
    const QString action = body.value("action").toString();
    const QString callId = body.value("callId").toString();
    if (action != QLatin1String("dial") && !callId.isEmpty() && callId != m_callId) {
        return;
    }
    if (action == QLatin1String("answer") && body.value("audio").toString() == QLatin1String("desktop")) {
        // The daemon cannot hand this agent the call audio stream yet
        // (docs/phone-link.md), so the call is answered on the phone.
        qWarning("wild-link-agent: call audio to the computer is not available yet; answered on the phone");
    }
    QDBusMessage msg;
    if (action == QLatin1String("answer")) {
        msg = QDBusMessage::createMethodCall(PHONE, PHONE_PATH, PHONE, "Answer");
    } else if (action == QLatin1String("decline") || action == QLatin1String("hangup")) {
        msg = QDBusMessage::createMethodCall(PHONE, PHONE_PATH, PHONE, "HangUp");
    } else if (action == QLatin1String("mute") || action == QLatin1String("unmute")) {
        msg = QDBusMessage::createMethodCall(PHONE, PHONE_PATH, PHONE, "SetMuted");
        msg << (action == QLatin1String("mute"));
    } else if (action == QLatin1String("dial")) {
        msg = QDBusMessage::createMethodCall(PHONE, PHONE_PATH, PHONE, "Dial");
        msg << body.value("phoneNumber").toString();
    } else {
        return;
    }
    QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
}
