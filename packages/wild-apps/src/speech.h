#pragma once

#include <QString>

// The platform voice for one app (Wild.Platform Speech): a connection to
// speech-dispatcher named after the app, so its sentences queue together
// and a screen reader's take their turn beside them. speech-dispatcher
// speaks through eSpeak NG today; another module (Piper) can take its
// place without apps changing.
class Speech
{
public:
    explicit Speech(const QString &appId);
    ~Speech();

    // locale: a BCP 47 tag or language ("en-GB", "de"); rate: -100 to 100.
    // important interrupts what is being said (a turn now), otherwise the
    // text queues. Returns an error ("absent", "failed") or empty.
    QString say(const QString &text, const QString &locale, int rate, bool important);
    void stop();

private:
    bool open();

    QString m_appId;
    // SPDConnection, which libspeechd declares as an unnamed struct.
    void *m_conn = nullptr;
};
