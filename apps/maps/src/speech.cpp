#include "speech.h"

#include <espeak-ng/speak_lib.h>

#include <QAudioFormat>
#include <QCoreApplication>
#include <QDir>
#include <QLocale>
#include <QMediaDevices>

// eSpeak NG keeps global state, so one synthesizer lives on one thread.
class Synthesizer : public QObject
{
    Q_OBJECT
public:
    void make(const QString &text)
    {
        m_pcm.clear();
        const QByteArray utf8 = text.toUtf8();
        espeak_Synth(utf8.constData(), size_t(utf8.size() + 1), 0, POS_CHARACTER, 0, espeakCHARS_UTF8, nullptr,
                     this);
        espeak_Synchronize();
        emit made(m_pcm);
    }
    static int collect(short *samples, int count, espeak_EVENT *events)
    {
        if (samples && count > 0 && events && events->user_data) {
            static_cast<Synthesizer *>(events->user_data)
                ->m_pcm.append(reinterpret_cast<const char *>(samples), qsizetype(count) * 2);
        }
        return 0;
    }

signals:
    void made(const QByteArray &pcm);

private:
    QByteArray m_pcm;
};

Speech::Speech()
{
    const QString data = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../share");
    m_rate = espeak_Initialize(AUDIO_OUTPUT_SYNCHRONOUS, 0, QDir::toNativeSeparators(data).toLocal8Bit().constData(),
                               espeakINITIALIZE_DONT_EXIT);
    if (m_rate <= 0) {
        qWarning("wild-maps: no voice: eSpeak NG data not found in %s", qPrintable(data));
        m_rate = 0;
        return;
    }
    espeak_SetSynthCallback(&Synthesizer::collect);
    // The phone's language and region, then the language alone, then English.
    const QString name = QLocale().name().toLower().replace('_', '-');
    if (espeak_SetVoiceByName(name.toLatin1().constData()) != EE_OK &&
        espeak_SetVoiceByName(name.section('-', 0, 0).toLatin1().constData()) != EE_OK) {
        espeak_SetVoiceByName("en-gb");
    }
    espeak_SetParameter(espeakRATE, 165, 0);

    m_synth = new Synthesizer;
    m_synth->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_synth, &QObject::deleteLater);
    connect(this, &Speech::synthesize, m_synth, &Synthesizer::make);
    connect(m_synth, &Synthesizer::made, this, &Speech::play);
    m_thread.start();
}

Speech::~Speech()
{
    stop();
    m_thread.quit();
    m_thread.wait();
    if (m_rate > 0) {
        espeak_Terminate();
    }
}

void Speech::say(const QString &text)
{
    if (available() && !text.trimmed().isEmpty()) {
        emit synthesize(text);
    }
}

void Speech::stop()
{
    m_queue.clear();
    if (m_sink) {
        m_sink->stop();
    }
}

void Speech::play(const QByteArray &pcm)
{
    if (pcm.isEmpty()) {
        return;
    }
    m_queue << pcm;
    if (!m_sink || m_sink->state() != QAudio::ActiveState) {
        playNext();
    }
}

void Speech::playNext()
{
    if (m_queue.isEmpty()) {
        return;
    }
    QAudioFormat format;
    format.setSampleRate(m_rate);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Int16);
    if (!m_sink) {
        m_sink = std::make_unique<QAudioSink>(QMediaDevices::defaultAudioOutput(), format);
        connect(m_sink.get(), &QAudioSink::stateChanged, this, [this](QAudio::State s) {
            if (s == QAudio::IdleState) {
                m_sink->stop();
                playNext();
            }
        });
    }
    m_buffer.close();
    m_buffer.setData(m_queue.takeFirst());
    m_buffer.open(QIODevice::ReadOnly);
    m_sink->start(&m_buffer);
}

#include "speech.moc"
