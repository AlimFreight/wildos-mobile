#include "platform.h"

#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSettings>
#include <QTimer>

Platform::Platform(bool demo, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
{
    // The GNOME setting is the one the shell and accessibility settings use.
    QProcess p;
    p.start("gsettings", {"get", "org.gnome.desktop.interface", "enable-animations"});
    if (p.waitForFinished(1000)) {
        m_reducedMotion = QString::fromUtf8(p.readAllStandardOutput()).trimmed() == "false";
    }
    const QSettings style("wildos", "style");
    m_textScale = qBound(1.0, style.value("textScale", 1.0).toReal(), 1.3);
}

void Platform::grabIfAsked(QQmlApplicationEngine &engine)
{
    const QString file = qEnvironmentVariable("WILD_APP_GRAB");
    if (file.isEmpty()) {
        return;
    }
    const int delay = qEnvironmentVariableIntValue("WILD_APP_GRAB_DELAY");
    QTimer::singleShot(delay > 0 ? delay : 1500, &engine, [&engine, file] {
        const auto roots = engine.rootObjects();
        auto *window = roots.isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(roots.first());
        if (window) {
            window->grabWindow().save(file);
        }
        QCoreApplication::exit(window ? 0 : 1);
    });
}

void Platform::playAlarm()
{
    if (m_demo || m_alarm) {
        return;
    }
    m_alarm = true;
    playAlarmOnce();
}

void Platform::playAlarmOnce()
{
    if (!m_alarm) {
        return;
    }
    const QString name = QSettings("wildos", "style").value("sounds/alarm", "rise").toString().toLower();
    QString file = "/usr/share/sounds/wildos/stereo/wildos-alarm-" + name + ".wav";
    if (!QFile::exists(file)) {
        file = "/usr/share/sounds/wildos/stereo/wildos-alarm-rise.wav";
    }
    m_alarmPlayer = new QProcess(this);
    connect(m_alarmPlayer, &QProcess::finished, m_alarmPlayer, &QObject::deleteLater);
    connect(m_alarmPlayer, &QProcess::finished, this, &Platform::playAlarmOnce);
    m_alarmPlayer->start("pw-play", {"--media-role=Alarm", file});
}

void Platform::stopAlarm()
{
    m_alarm = false;
    if (m_alarmPlayer) {
        m_alarmPlayer->kill();
    }
}

void Platform::playKeyTone(const QString &key)
{
    if (m_demo || !QSettings("wildos", "style").value("sounds/dialTones", true).toBool()) {
        return;
    }
    static const QHash<QString, QString> names = {{"*", "star"}, {"#", "hash"}};
    const QString name = names.value(key, key);
    if (name.size() != 1 && name != u"star" && name != u"hash") {
        return;
    }
    const QString file = "/usr/share/wild-phone/tones/dtmf-" + name + ".wav";
    auto *player = new QProcess(this);
    connect(player, &QProcess::finished, player, &QObject::deleteLater);
    player->start("pw-play", {"--media-role=Phone", "--volume=0.5", file});
}
