#include "haptics.h"

#include "gsetting.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QVariantMap>

// A finger dragging across a run of detents asks for more ticks than a
// motor can play apart; closer than this they blur into a buzz.
static constexpr int MinGapMs = 30;

Haptics::Haptics(QObject *parent)
    : QObject(parent)
{
    m_profile = new GSetting("org.sigxcpu.feedbackd", "profile", this);
    connect(m_profile, &GSetting::changed, this, &Haptics::enabledChanged);
    reload();
}

void Haptics::reload()
{
    QSettings s(QStringLiteral("wildos"), QStringLiteral("style"));
    m_touch = s.value("haptics/touch", true).toBool();
    m_touchSound = s.value("sounds/touch", false).toBool();
    applyTheme(s);
}

// The user's feedbackd theme is the shell's (data/feedbackd/wildos.json)
// with Settings' choices on top, written again whenever they change and
// at every start, so package updates reach it:
//   quiet  a Dummy feedback in place of the phone theme's vibration for
//          calls, notifications or alarms turned off in Vibration;
//   full   the ringtone and alarm sound picked (the Wild OS sound theme,
//          data/sounds), and the shell's own sounds (charging, lock, key).
// Sounds go in full only, so feedbackd's profile (the ringer: vibrate or
// silent) still decides whether anything plays.
void Haptics::applyTheme(const QSettings &s)
{
    static const char *Shipped = "/usr/share/wild-shell/feedbackd/wildos.json";
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/feedbackd/themes";
    const QString path = dir + "/wildos.json";

    QStringList quiet;
    if (!s.value("haptics/ring", true).toBool()) {
        quiet << "phone-incoming-call";
    }
    if (!s.value("haptics/notifications", true).toBool()) {
        quiet << "message-new-instant" << "message-new-sms" << "message-new-email" << "notification-new-generic";
    }
    if (!s.value("haptics/alarms", true).toBool()) {
        quiet << "alarm-clock-elapsed";
    }
    QJsonArray full;
    auto sound = [&full](const QString &event, const QString &effect) {
        full.append(effect.isEmpty() ? QJsonObject{{"event-name", event}, {"type", "Dummy"}}
                                     : QJsonObject{{"event-name", event}, {"type", "Sound"}, {"effect", effect}});
    };
    static const QStringList rings = {"tide", "glass", "pulse", "orbit", "silent"};
    static const QStringList alarmSounds = {"rise", "bells", "dawn"};
    const QString ring = s.value("sounds/ringtone", "tide").toString();
    const QString alarm = s.value("sounds/alarm", "rise").toString();
    sound("phone-incoming-call", ring == "silent" ? QString() : "wildos-ring-" + (rings.contains(ring) ? ring : "tide"));
    sound("alarm-clock-elapsed", "wildos-alarm-" + (alarmSounds.contains(alarm) ? alarm : "rise"));
    sound("wildos-charging", "wildos-charging");
    sound("wildos-lock", "wildos-lock");
    sound("wildos-key", "wildos-key");
    sound("wildos-touch", "wildos-touch");

    QFile shipped(QString::fromLatin1(Shipped));
    if (!shipped.open(QIODevice::ReadOnly)) {
        return;
    }
    QJsonObject theme = QJsonDocument::fromJson(shipped.readAll()).object();
    QJsonArray profiles = theme.value("profiles").toArray();
    bool hadFull = false;
    for (int i = 0; i < profiles.size(); i++) {
        QJsonObject p = profiles.at(i).toObject();
        QJsonArray feedbacks = p.value("feedbacks").toArray();
        const QString name = p.value("name").toString();
        if (name == QLatin1String("quiet")) {
            for (const QString &event : quiet) {
                feedbacks.append(QJsonObject{{"event-name", event}, {"type", "Dummy"}});
            }
        } else if (name == QLatin1String("full")) {
            hadFull = true;
            for (const QJsonValue &f : full) {
                feedbacks.append(f);
            }
        }
        p.insert("feedbacks", feedbacks);
        profiles.replace(i, p);
    }
    if (!hadFull) {
        profiles.prepend(QJsonObject{{"name", "full"}, {"feedbacks", full}});
    }
    theme.insert("profiles", profiles);
    const QByteArray after = QJsonDocument(theme).toJson();

    QDir().mkpath(dir);
    QByteArray before;
    if (!QFileInfo(path).isSymLink()) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            before = f.readAll();
        }
    }
    if (after == before) {
        return;
    }
    QFile::remove(path);
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) {
        return;
    }
    out.write(after);
    out.commit();
    // feedbackd reads its theme again on SIGHUP.
    QProcess::startDetached(QStringLiteral("pkill"), {QStringLiteral("-HUP"), QStringLiteral("-x"), QStringLiteral("feedbackd")});
}

bool Haptics::enabled() const
{
    return m_profile->valid() && m_profile->value().toString() != QLatin1String("silent");
}

void Haptics::tick()
{
    trigger("wildos-tick");
    touchSound();
}
void Haptics::toggle()
{
    trigger("wildos-toggle", true);
    touchSound();
}

// Settings > Sound > Touch sounds: a soft tick with a key or tile press.
// It goes through feedbackd's own profile, so vibrate and silent mute it.
void Haptics::touchSound()
{
    if (!m_touchSound) {
        return;
    }
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.sigxcpu.Feedback"),
                                                    QStringLiteral("/org/sigxcpu/Feedback"),
                                                    QStringLiteral("org.sigxcpu.Feedback"),
                                                    QStringLiteral("TriggerFeedback"));
    m << QStringLiteral("org.wildos.Shell") << QStringLiteral("wildos-touch") << QVariantMap{} << -1;
    m.setAutoStartService(true);
    QDBusConnection::sessionBus().send(m);
}
void Haptics::threshold() { trigger("wildos-threshold", true); }
void Haptics::crossed(bool past) { trigger(past ? "wildos-threshold" : "wildos-threshold-back", true); }
void Haptics::lift() { trigger("wildos-lift", true); }
void Haptics::edge() { trigger("wildos-edge", true); }
void Haptics::success() { trigger("wildos-success", true); }
void Haptics::error() { trigger("wildos-error", true); }

// Only ticks are thinned out: they come in runs. A change of state always
// plays, even right after a tick, or the unlock after the last key's tick
// would be lost.
void Haptics::trigger(const char *event, bool always)
{
    if (!enabled() || !m_touch) {
        return;
    }
    if (!always && m_last.isValid() && m_last.elapsed() < MinGapMs) {
        return;
    }
    m_last.start();
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.sigxcpu.Feedback"),
                                                    QStringLiteral("/org/sigxcpu/Feedback"),
                                                    QStringLiteral("org.sigxcpu.Feedback"),
                                                    QStringLiteral("TriggerFeedback"));
    m << QStringLiteral("org.wildos.Shell") << QString::fromLatin1(event)
      << QVariantMap{{QStringLiteral("profile"), QStringLiteral("quiet")}} << -1;
    // feedbackd is started by D-Bus on first use; the call never waits for it.
    m.setAutoStartService(true);
    QDBusConnection::sessionBus().send(m);
}
