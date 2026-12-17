#include "sound.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

static QString run(const QString &program, const QStringList &args)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(1500) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        return {};
    }
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}

Sound::Sound(QObject *parent)
    : QObject(parent)
{
    // Volume keys and other apps change the level too; a light poll keeps
    // the slider honest without a PipeWire client of our own.
    m_poll.setInterval(2000);
    connect(&m_poll, &QTimer::timeout, this, &Sound::refresh);
    m_poll.start();
    refresh();
}

void Sound::refresh()
{
    // Skip a poll right after a change so the slider does not jump back.
    if (QDateTime::currentMSecsSinceEpoch() - m_lastSet < 1500) {
        return;
    }
    const QString out = run("wpctl", {"get-volume", "@DEFAULT_AUDIO_SINK@"});
    const auto m = QRegularExpression("Volume: ([0-9.]+)").match(out);
    m_available = m.hasMatch();
    if (m_available) {
        m_volume = qBound(0, qRound(m.captured(1).toDouble() * 100), 100);
        m_muted = out.contains("[MUTED]");
        const QString inspect = run("wpctl", {"inspect", "@DEFAULT_AUDIO_SINK@"});
        const auto d = QRegularExpression("node\\.description = \"([^\"]+)\"").match(inspect);
        m_output = d.hasMatch() ? d.captured(1) : QString();
    }
    QString profile = run("gsettings", {"get", "org.sigxcpu.feedbackd", "profile"});
    profile.remove('\'');
    m_ringMode = profile;
    emit changed();
}

QString Sound::summary() const
{
    if (m_ringMode == "full") {
        return tr("Ring and vibrate");
    }
    if (m_ringMode == "quiet") {
        return tr("Vibrate only");
    }
    if (m_ringMode == "silent") {
        return tr("Silent");
    }
    if (!m_available) {
        return tr("No speaker found");
    }
    return m_muted ? tr("Muted") : tr("Volume %1%").arg(m_volume);
}

// The volume with the balance (style.conf audio/balance, 50 centred): off
// centre, one side is turned down by setting the channels apart, which
// wpctl cannot do. The shell's volume keys do the same.
void Sound::applyVolume()
{
    const int balance = qBound(0, QSettings(QStringLiteral("wildos"), QStringLiteral("style")).value("audio/balance", 50).toInt(), 100);
    if (balance == 50) {
        QProcess::startDetached("wpctl", {"set-volume", "@DEFAULT_AUDIO_SINK@", QString::number(m_volume / 100.0, 'f', 2)});
        return;
    }
    const int left = qRound(m_volume * qMin(1.0, (100 - balance) / 50.0));
    const int right = qRound(m_volume * qMin(1.0, balance / 50.0));
    QProcess::startDetached("pactl", {"set-sink-volume", "@DEFAULT_SINK@", QString::number(left) + "%", QString::number(right) + "%"});
}

void Sound::setBalance(int balance)
{
    QSettings s(QStringLiteral("wildos"), QStringLiteral("style"));
    s.setValue("audio/balance", qBound(0, balance, 100));
    s.sync();
    applyVolume();
    emit changed();
}

int Sound::balance() const
{
    return qBound(0, QSettings(QStringLiteral("wildos"), QStringLiteral("style")).value("audio/balance", 50).toInt(), 100);
}

// Mono audio: every ALSA output node made mono, so PipeWire mixes both
// channels down and plays the result from both speakers. WirePlumber
// reads it at start, so it is restarted (a moment of silence).
static QString monoConf()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + "/wireplumber/wireplumber.conf.d/90-wildos-mono.conf";
}

bool Sound::mono() const
{
    return QFile::exists(monoConf());
}

void Sound::setMono(bool on)
{
    if (on == mono()) {
        return;
    }
    if (on) {
        QDir().mkpath(QFileInfo(monoConf()).path());
        QFile f(monoConf());
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            return;
        }
        f.write("# Written by Wild OS Settings: Mono audio.\n"
                "monitor.alsa.rules = [\n"
                "  {\n"
                "    matches = [ { node.name = \"~alsa_output.*\" } ]\n"
                "    actions = { update-props = { audio.channels = 1, audio.position = [ \"MONO\" ] } }\n"
                "  }\n"
                "]\n");
    } else {
        QFile::remove(monoConf());
    }
    QProcess::startDetached("systemctl", {"--user", "restart", "wireplumber.service"});
    emit changed();
}

void Sound::setVolume(int percent)
{
    m_lastSet = QDateTime::currentMSecsSinceEpoch();
    m_volume = qBound(0, percent, 100);
    applyVolume();
    if (m_muted && m_volume > 0) {
        m_muted = false;
        QProcess::startDetached("wpctl", {"set-mute", "@DEFAULT_AUDIO_SINK@", "0"});
    }
    emit changed();
}

void Sound::setMuted(bool on)
{
    m_lastSet = QDateTime::currentMSecsSinceEpoch();
    m_muted = on;
    QProcess::startDetached("wpctl", {"set-mute", "@DEFAULT_AUDIO_SINK@", on ? "1" : "0"});
    emit changed();
}

void Sound::setRingMode(const QString &mode)
{
    if (mode != "full" && mode != "quiet" && mode != "silent") {
        return;
    }
    QProcess::startDetached("gsettings", {"set", "org.sigxcpu.feedbackd", "profile", mode});
    m_ringMode = mode;
    emit changed();
}
