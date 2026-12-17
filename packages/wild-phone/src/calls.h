// Calls through ModemManager's Voice interface, call audio through
// callaudiod (earpiece, speaker, mute) and the ringtone through feedbackd.
// One call at a time is shown; a second incoming call waits behind it.
#pragma once

#include "modem.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QFileSystemWatcher>
#include <QTimer>

class Calls : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool inCall READ inCall NOTIFY changed)
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString number READ number NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString label READ label NOTIFY changed)
    Q_PROPERTY(int seconds READ seconds NOTIFY secondsChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY audioChanged)
    Q_PROPERTY(bool speaker READ speaker NOTIFY audioChanged)
    Q_PROPERTY(bool canHold READ canHold NOTIFY changed)
    // Ringing in Do not disturb from someone modes.conf does not let
    // through: no sound, no window.
    Q_PROPERTY(bool silenced READ silenced NOTIFY changed)
public:
    Calls(Modem *modem, bool demo, QObject *parent = nullptr);

    // "", "dialing", "ringing", "incoming", "active", "held", "ended"
    QString state() const { return m_state; }
    bool inCall() const { return !m_state.isEmpty(); }
    QString number() const { return m_number; }
    QString name() const { return m_name; }
    QString label() const { return m_label; }
    int seconds() const;
    bool muted() const { return m_muted; }
    bool speaker() const { return m_speaker; }
    bool canHold() const { return false; }

    Q_INVOKABLE void dial(const QString &number);
    Q_INVOKABLE void accept();
    Q_INVOKABLE void hangup();
    // The ring stops; the call keeps ringing in until answered or declined.
    void silenceRinging();
    Q_INVOKABLE void sendTone(const QString &key);
    Q_INVOKABLE void setMuted(bool on);
    Q_INVOKABLE void setSpeaker(bool on);
    // Emergency location (aml.h) for calls to emergency numbers.
    void setEmergencyLocation(class EmergencyLocation *location) { m_location = location; }

signals:
    void changed();
    void secondsChanged();
    void audioChanged();
    // An incoming call or a call started elsewhere: bring the window up.
    void showRequested();
    void failed(const QString &message);

private slots:
    void onCallAdded();
    void onCallChanged();

private:
    void applyCallVolume();
    class EmergencyLocation *m_location = nullptr;
    void watchVoice();
    void track(const QString &callPath);
    void readCall();
    void setState(const QString &s);
    void startAudio(bool on);
    void ring(bool on);
    bool mayRing(const QString &number);
    bool silenced() const { return m_silenced; }

    Modem *m_modem;
    bool m_demo = false;
    QString m_voicePath;
    QString m_callPath;
    QString m_state;
    QString m_number;
    QString m_name;
    QString m_label;
    bool m_muted = false;
    bool m_speaker = false;
    bool m_silenced = false;
    QHash<QString, QDateTime> m_lastCallFrom;
    QElapsedTimer m_clock;
    int m_secondsBase = 0;
    QTimer m_tick;
    QFileSystemWatcher m_styleWatch;
    QTimer m_endLinger;
    uint m_ringId = 0;
};
