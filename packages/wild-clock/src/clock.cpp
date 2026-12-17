#include "clock.h"

#include "schedule.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSettings>

Clock::Clock(QObject *parent)
    : QObject(parent)
{
    const QString dir = QFileInfo(Schedule::path()).absolutePath();
    QDir().mkpath(dir);
    m_watch.addPath(dir);
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(150);
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(&m_debounce, &QTimer::timeout, this, &Clock::reload);
    // An alarm nobody stops rings for ten minutes, as on Android.
    m_giveUp.setSingleShot(true);
    m_giveUp.setInterval(10 * 60 * 1000);
    connect(&m_giveUp, &QTimer::timeout, this, &Clock::stopRinging);
    reload();
}

Clock::~Clock()
{
    stopRinging();
}

void Clock::reload()
{
    const QJsonObject all = Schedule::load();
    QVariantList list;
    for (const QJsonValue &v : all.value("alarms").toArray()) {
        list << v.toObject().toVariantMap();
    }
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap x = a.toMap(), y = b.toMap();
        return x.value("hour").toInt() * 60 + x.value("minute").toInt() < y.value("hour").toInt() * 60 + y.value("minute").toInt();
    });
    m_alarms = list;
    const QJsonObject timer = all.value("timer").toObject();
    m_timerEnd = timer.value("end").toDouble();
    m_timerSeconds = timer.value("seconds").toInt();
    emit changed();
}

void Clock::edit(const std::function<void(QJsonObject &)> &change)
{
    QJsonObject all = Schedule::load();
    change(all);
    Schedule::save(all);
    reload();
}

static QJsonArray dayArray(const QVariantList &days)
{
    QJsonArray out;
    for (const QVariant &d : days) {
        if (d.toInt() >= 1 && d.toInt() <= 7) {
            out.append(d.toInt());
        }
    }
    return out;
}

QString Clock::addAlarm(int hour, int minute, const QVariantList &days, const QString &label)
{
    const QString id = QString::number(QRandomGenerator::global()->generate64(), 36);
    edit([&](QJsonObject &all) {
        QJsonArray alarms = all.value("alarms").toArray();
        alarms.append(QJsonObject{{"id", id}, {"hour", hour}, {"minute", minute},
                                  {"days", dayArray(days)}, {"label", label.trimmed()}, {"on", true}});
        all["alarms"] = alarms;
    });
    return id;
}

void Clock::updateAlarm(const QString &id, int hour, int minute, const QVariantList &days, const QString &label)
{
    edit([&](QJsonObject &all) {
        QJsonArray alarms = all.value("alarms").toArray();
        for (int i = 0; i < alarms.size(); ++i) {
            QJsonObject a = alarms.at(i).toObject();
            if (a.value("id").toString() == id) {
                a["hour"] = hour;
                a["minute"] = minute;
                a["days"] = dayArray(days);
                a["label"] = label.trimmed();
                // Changing an alarm means wanting it.
                a["on"] = true;
                alarms.replace(i, a);
            }
        }
        all["alarms"] = alarms;
    });
}

void Clock::removeAlarm(const QString &id)
{
    edit([&](QJsonObject &all) {
        QJsonArray alarms = all.value("alarms").toArray();
        for (int i = alarms.size() - 1; i >= 0; --i) {
            if (alarms.at(i).toObject().value("id").toString() == id) {
                alarms.removeAt(i);
            }
        }
        all["alarms"] = alarms;
        if (all.value("snooze").toObject().value("id").toString() == id) {
            all.remove("snooze");
        }
    });
}

void Clock::setAlarmOn(const QString &id, bool on)
{
    edit([&](QJsonObject &all) {
        QJsonArray alarms = all.value("alarms").toArray();
        for (int i = 0; i < alarms.size(); ++i) {
            QJsonObject a = alarms.at(i).toObject();
            if (a.value("id").toString() == id) {
                a["on"] = on;
                alarms.replace(i, a);
            }
        }
        all["alarms"] = alarms;
        // Turning an alarm off also drops a snooze of it.
        if (!on && all.value("snooze").toObject().value("id").toString() == id) {
            all.remove("snooze");
        }
    });
}

QVariantMap Clock::alarm(const QString &id) const
{
    for (const QVariant &v : m_alarms) {
        if (v.toMap().value("id").toString() == id) {
            return v.toMap();
        }
    }
    return {};
}

QString Clock::ringsIn(const QString &id) const
{
    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime t = Schedule::nextFor(QJsonObject::fromVariantMap(alarm(id)), now);
    if (!t.isValid()) {
        return {};
    }
    const qint64 mins = (now.secsTo(t) + 59) / 60;
    const qint64 days = mins / (24 * 60), hours = (mins / 60) % 24, rest = mins % 60;
    if (days > 0) {
        return tr("Rings in %1 d %2 h").arg(days).arg(hours);
    }
    if (hours > 0) {
        return tr("Rings in %1 h %2 min").arg(hours).arg(rest);
    }
    return tr("Rings in %n min", "", int(rest));
}

void Clock::startTimer(int seconds)
{
    if (seconds <= 0) {
        return;
    }
    const double end = double(QDateTime::currentMSecsSinceEpoch() + qint64(seconds) * 1000);
    edit([&](QJsonObject &all) { all["timer"] = QJsonObject{{"end", end}, {"seconds", seconds}}; });
}

void Clock::cancelTimer()
{
    edit([](QJsonObject &all) { all.remove("timer"); });
}

void Clock::snooze(const QString &id, int minutes)
{
    stopRinging();
    if (id == u"timer") {
        return;
    }
    const double until = double(QDateTime::currentMSecsSinceEpoch() + qint64(minutes) * 60000);
    edit([&](QJsonObject &all) { all["snooze"] = QJsonObject{{"id", id}, {"until", until}}; });
}

void Clock::startRinging()
{
    if (m_ringing) {
        return;
    }
    m_ringing = true;
    emit ringingChanged();
    playOnce();
    vibrate(true);
    m_giveUp.start();
}

void Clock::stopRinging()
{
    m_giveUp.stop();
    if (!m_ringing) {
        return;
    }
    m_ringing = false;
    if (m_player) {
        m_player->kill();
    }
    vibrate(false);
    emit ringingChanged();
}

// Settings > Sound: the alarm sound (sounds/alarm) and the Alarms volume
// (sounds/alarmVolume) in style.conf.
void Clock::playOnce()
{
    if (!m_ringing) {
        return;
    }
    const QSettings style(QStringLiteral("wildos"), QStringLiteral("style"));
    const QString name = style.value("sounds/alarm", "rise").toString().toLower();
    QString file = "/usr/share/sounds/wildos/stereo/wildos-alarm-" + name + ".wav";
    if (!QFile::exists(file)) {
        file = "/usr/share/sounds/wildos/stereo/wildos-alarm-rise.wav";
    }
    const double volume = qBound(5, style.value("sounds/alarmVolume", 80).toInt(), 100) / 100.0;
    m_player = new QProcess(this);
    connect(m_player, &QProcess::finished, m_player, &QObject::deleteLater);
    connect(m_player, &QProcess::finished, this, &Clock::playOnce);
    m_player->start("pw-play", {"--media-role=Alarm", "--volume=" + QString::number(volume, 'f', 2), file});
}

// feedbackd's alarm event with its quiet profile: vibration only (the sound
// is ours), or none when Alarm vibration is off in Settings. A timeout of 0
// repeats it until it is ended.
void Clock::vibrate(bool on)
{
    static uint id = 0;
    auto bus = QDBusConnection::sessionBus();
    if (on) {
        QDBusMessage m = QDBusMessage::createMethodCall("org.sigxcpu.Feedback", "/org/sigxcpu/Feedback",
                                                        "org.sigxcpu.Feedback", "TriggerFeedback");
        m << QStringLiteral("org.wildos.Clock") << QStringLiteral("alarm-clock-elapsed")
          << QVariantMap{{"profile", "quiet"}} << 0;
        const QDBusMessage r = bus.call(m, QDBus::Block, 2000);
        id = r.arguments().isEmpty() ? 0 : r.arguments().first().toUInt();
    } else if (id != 0) {
        QDBusMessage m = QDBusMessage::createMethodCall("org.sigxcpu.Feedback", "/org/sigxcpu/Feedback",
                                                        "org.sigxcpu.Feedback", "EndFeedback");
        m << id;
        bus.call(m, QDBus::NoBlock);
        id = 0;
    }
}
