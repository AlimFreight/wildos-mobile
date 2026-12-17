// The feature modules wild-link-agent runs, one per Protocol v1 module.
#pragma once

#include "agent.h"

#include <QHash>
#include <QSet>
#include <QTimer>

class Clipboard;

// kdeconnect.notification*: the shade's notifications on the computer, with
// reply, actions and dismiss in step (wild-shell's
// org.wildos.Shell.Notifications).
class Notifications : public Module
{
    Q_OBJECT
public:
    explicit Notifications(Agent *agent);
    QString feature() const override { return QStringLiteral("notifications"); }
    QStringList types() const override;
    void received(qint64 id, const QString &type, const QJsonObject &body) override;
    void connected() override;

private slots:
    void onPosted(const QVariantMap &n);
    void onRemoved(uint id);

private:
    void subscribe();
    bool mirrored(const QVariantMap &n) const;
    QJsonObject packet(const QVariantMap &n) const;

    QHash<uint, QVariantMap> m_shown;
};

// kdeconnect.battery: the level and charging state, from UPower.
class Battery : public Module
{
    Q_OBJECT
public:
    explicit Battery(Agent *agent);
    QString feature() const override { return QStringLiteral("battery"); }
    QStringList types() const override { return {QStringLiteral("kdeconnect.battery.request")}; }
    void received(qint64, const QString &, const QJsonObject &) override { report(true); }
    void connected() override { report(true); }

private slots:
    void onChanged();

private:
    void report(bool always);
    int m_level = -1;
    bool m_charging = false;
};

// kdeconnect.connectivity_report: the mobile network and its signal, from
// ModemManager, as KDE Connect's Android app sends it (bars 0 to 4). Nothing
// is sent while no modem is up, so the computer draws no made-up bars.
class Connectivity : public Module
{
    Q_OBJECT
public:
    explicit Connectivity(Agent *agent);
    QString feature() const override { return QStringLiteral("telephony"); }
    QStringList types() const override { return {QStringLiteral("kdeconnect.connectivity_report.request")}; }
    void received(qint64, const QString &, const QJsonObject &) override { report(true); }
    void connected() override { report(true); }

private slots:
    void onChanged();

private:
    void report(bool always);
    QJsonObject m_last;
    // Signal moves all the time: at most one report every 3 s.
    QTimer m_settle;
};

// kdeconnect.findmyphone.request: ring loudly, Do not disturb or not,
// until the person stops it on the phone or 30 seconds pass.
class FindMyPhone : public Module
{
    Q_OBJECT
public:
    explicit FindMyPhone(Agent *agent);
    QString feature() const override { return QStringLiteral("findmyphone"); }
    QStringList types() const override { return {QStringLiteral("kdeconnect.findmyphone.request")}; }
    void received(qint64 id, const QString &type, const QJsonObject &body) override;

private slots:
    void onAction(uint id, const QString &action);

private:
    void stop();
    uint m_feedback = 0;
    uint m_notification = 0;
    QTimer m_timeout;
};

// kdeconnect.mpris: what the phone is playing, and play, pause, skip,
// seek and volume from the computer, through MPRIS.
class Media : public Module
{
    Q_OBJECT
public:
    explicit Media(Agent *agent);
    QString feature() const override { return QStringLiteral("mpris"); }
    QStringList types() const override { return {QStringLiteral("kdeconnect.mpris.request")}; }
    void received(qint64 id, const QString &type, const QJsonObject &body) override;
    void connected() override { sendList(); }

private slots:
    void onPropertiesChanged(const QString &iface, const QVariantMap &changed, const QStringList &invalidated);
    void onNameOwnerChanged(const QString &name, const QString &from, const QString &to);

private:
    QStringList players() const;
    QString serviceOf(const QString &player) const;
    void sendList();
    void sendNowPlaying(const QString &player);
    QHash<QString, QString> m_names;
};

// kdeconnect.clipboard: text copied on one side pastes on the other.
// Passwords and one-time codes never leave the phone by themselves.
class SharedClipboard : public Module
{
    Q_OBJECT
public:
    SharedClipboard(Agent *agent, Clipboard *clipboard);
    QString feature() const override { return QStringLiteral("clipboard"); }
    QStringList types() const override;
    void received(qint64 id, const QString &type, const QJsonObject &body) override;
    void connected() override;

private:
    Clipboard *m_clipboard;
};

// kdeconnect.share.request both ways (files, links and text), and
// wildos.files.browse: a read-only listing of the phone's own folders.
class Share : public Module
{
    Q_OBJECT
public:
    explicit Share(Agent *agent);
    QString feature() const override { return QStringLiteral("share"); }
    QStringList types() const override;
    void received(qint64 id, const QString &type, const QJsonObject &body) override;

private slots:
    void onAction(uint id, const QString &action);

private:
    void receiveFile(qint64 id, const QJsonObject &body);
    void browse(const QString &type, const QJsonObject &body);
    QString confined(const QString &path, QString *why) const;
    QHash<uint, QString> m_opens;
};

// wildos.hotspot.*: the computer turns on the phone's hotspot from its
// network menu. The password goes once, in answer to that request, and
// never otherwise.
class Hotspot : public Module
{
    Q_OBJECT
public:
    explicit Hotspot(Agent *agent);
    QString feature() const override { return QStringLiteral("hotspot"); }
    QStringList types() const override { return {QStringLiteral("wildos.hotspot.request")}; }
    void received(qint64 id, const QString &type, const QJsonObject &body) override;

private:
    void state(bool withSecret);
};

// wildos.lock.request and wildos.duress lock the phone (the daemon's lock
// feature). A duress lock is never written to the log.
class Lock : public Module
{
    Q_OBJECT
public:
    explicit Lock(Agent *agent) : Module(agent) {}
    QString feature() const override { return QStringLiteral("lock"); }
    QStringList types() const override { return {QStringLiteral("wildos.lock.request"), QStringLiteral("wildos.duress")}; }
    void received(qint64 id, const QString &type, const QJsonObject &body) override;
};

// kdeconnect.sms.*: the phone's texts on the computer, through Messages
// (org.wildos.Messages). One-time codes carry "sensitive": true.
class Texts : public Module
{
    Q_OBJECT
public:
    explicit Texts(Agent *agent);
    QString feature() const override { return QStringLiteral("sms"); }
    QStringList types() const override;
    void received(qint64 id, const QString &type, const QJsonObject &body) override;

private slots:
    void onTextAdded(const QString &json);
};

// kdeconnect.telephony and wildos.call.control: the computer rings with
// the phone and answers, declines, mutes and dials through it (Phone,
// org.wildos.Phone).
class Telephony : public Module
{
    Q_OBJECT
public:
    explicit Telephony(Agent *agent);
    QString feature() const override { return QStringLiteral("telephony"); }
    QStringList types() const override { return {QStringLiteral("wildos.call.control")}; }
    void received(qint64 id, const QString &type, const QJsonObject &body) override;
    void connected() override;

private slots:
    void onCallChanged(const QString &state, const QString &number, const QString &name);

private:
    QString m_state;
    QString m_number;
    QString m_name;
    QString m_callId;
};

// New photos and screenshots go to the computer by themselves
// (kdeconnect.share.request with kind "photo", Protocol v1), only those
// taken since the computer was paired, each until it has gone once.
class Photos : public Module
{
    Q_OBJECT
public:
    explicit Photos(Agent *agent);
    QString feature() const override { return QStringLiteral("share"); }
    QStringList types() const override { return {}; }
    void received(qint64, const QString &, const QJsonObject &) override {}
    void connected() override;

private:
    void sendNew();
    QStringList m_folders;
    QTimer m_settle;
};

// A one-time code in a text or a notification: 4 to 8 digits next to a
// word that says what it is.
bool looksLikeCode(const QString &text);
// A notification on the phone itself, through the shell. Returns its id.
uint notify(const QString &summary, const QString &body, const QStringList &actions = {}, uint replaces = 0);
