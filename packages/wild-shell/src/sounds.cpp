#include "sounds.h"

#include "gsetting.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QVariantMap>

static const QString SoundDir = QStringLiteral("/usr/share/sounds/wildos/stereo/");
// Within this of the last one, an app's next notification is part of the
// same burst.
static constexpr qint64 BurstMs = 60 * 1000;

Sounds::Sounds(QObject *parent)
    : QObject(parent)
{
    m_profile = new GSetting("org.sigxcpu.feedbackd", "profile", this);
}

bool Sounds::ringing() const
{
    return !m_profile->valid() || m_profile->value().toString() == QLatin1String("full");
}

void Sounds::trigger(const QString &event, const QString &profile)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.sigxcpu.Feedback"),
                                                    QStringLiteral("/org/sigxcpu/Feedback"),
                                                    QStringLiteral("org.sigxcpu.Feedback"),
                                                    QStringLiteral("TriggerFeedback"));
    QVariantMap hints;
    if (!profile.isEmpty()) {
        hints.insert(QStringLiteral("profile"), profile);
    }
    m << QStringLiteral("org.wildos.Shell") << event << hints << -1;
    m.setAutoStartService(true);
    QDBusConnection::sessionBus().send(m);
}

void Sounds::notification(const QString &app, bool suppressSound)
{
    // The phone theme's vibration for it (or the Dummy Settings put there).
    trigger(QStringLiteral("notification-new-generic"), QStringLiteral("quiet"));

    QSettings s(QStringLiteral("wildos"), QStringLiteral("style"));
    const QString name = s.value("sounds/notification", "drop").toString();
    if (suppressSound || name == QLatin1String("none") || !ringing()) {
        return;
    }
    const QString file = SoundDir + "wildos-notify-" + name + ".wav";
    if (!QFile::exists(file)) {
        return;
    }
    // Android 15's cooldown: the second of a burst at 40%, the rest at 20%.
    Burst &b = m_bursts[app];
    const bool inBurst = b.last.isValid() && b.last.elapsed() < BurstMs;
    b.count = inBurst ? b.count + 1 : 0;
    b.last.start();
    double level = qBound(0, s.value("sounds/volume", 55).toInt(), 100) / 100.0;
    if (s.value("sounds/cooldown", true).toBool() && b.count > 0) {
        level *= b.count == 1 ? 0.4 : 0.2;
    }
    if (level <= 0.01) {
        return;
    }
    // Perceived loudness: the slider is closer to even steps squared.
    QProcess::startDetached(QStringLiteral("pw-play"),
                            {QStringLiteral("--media-role=Notification"),
                             QStringLiteral("--volume=%1").arg(level * level, 0, 'f', 3), file});
}

void Sounds::charging()
{
    if (QSettings(QStringLiteral("wildos"), QStringLiteral("style")).value("sounds/charging", true).toBool()) {
        trigger(QStringLiteral("wildos-charging"), QStringLiteral("full"));
    }
}

void Sounds::locked()
{
    if (QSettings(QStringLiteral("wildos"), QStringLiteral("style")).value("sounds/lock", false).toBool()) {
        trigger(QStringLiteral("wildos-lock"), QStringLiteral("full"));
    }
}
