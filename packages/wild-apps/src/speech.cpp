#include "speech.h"

#include <libspeechd.h>

Speech::Speech(const QString &appId)
    : m_appId(appId)
{
}

Speech::~Speech()
{
    if (m_conn) {
        spd_close(static_cast<SPDConnection *>(m_conn));
    }
}

bool Speech::open()
{
    if (m_conn) {
        return true;
    }
    char *error = nullptr;
    const QByteArray client = m_appId.toUtf8();
    // Autospawns the user's speech-dispatcher if it is not running yet.
    m_conn = spd_open2(client.constData(), "wild-apps", "main", SPD_MODE_THREADED, nullptr, 1, &error);
    if (!m_conn) {
        qWarning("wild-apps: no speech service: %s", error ? error : "unknown error");
        free(error);
        return false;
    }
    return true;
}

QString Speech::say(const QString &text, const QString &locale, int rate, bool important)
{
    if (text.trimmed().isEmpty()) {
        return {};
    }
    if (!open()) {
        return QStringLiteral("absent");
    }
    if (!locale.isEmpty()) {
        // speech-dispatcher takes a language, optionally with a region
        // ("en-gb"); eSpeak NG picks the voice from it.
        spd_set_language(static_cast<SPDConnection *>(m_conn), locale.toLower().replace('_', '-').toUtf8().constData());
    }
    spd_set_voice_rate(static_cast<SPDConnection *>(m_conn), qBound(-100, rate, 100));
    if (important) {
        spd_cancel(static_cast<SPDConnection *>(m_conn));
    }
    const QByteArray utf8 = text.left(2000).toUtf8();
    if (spd_say(static_cast<SPDConnection *>(m_conn), important ? SPD_IMPORTANT : SPD_MESSAGE, utf8.constData()) < 0) {
        spd_close(static_cast<SPDConnection *>(m_conn));
        m_conn = nullptr;
        return QStringLiteral("failed");
    }
    return {};
}

void Speech::stop()
{
    if (m_conn) {
        spd_cancel(static_cast<SPDConnection *>(m_conn));
    }
}
