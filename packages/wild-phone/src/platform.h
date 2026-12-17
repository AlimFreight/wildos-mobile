// What the app needs to know about the phone it runs on: reduced motion,
// the user's text size, and whether it was started in demo mode.
#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>

class QQmlApplicationEngine;

class Platform : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool reducedMotion READ reducedMotion CONSTANT)
    Q_PROPERTY(qreal textScale READ textScale CONSTANT)
    Q_PROPERTY(bool demo READ demo CONSTANT)
    // WILD_APP_PREVIEW=1 draws the boards' status row and home indicator, for
    // screenshots taken outside the shell.
    Q_PROPERTY(bool previewChrome READ previewChrome CONSTANT)
    // WILD_APP_STATE names a screen to open at start (for example "share"),
    // so each design board can be compared without driving the app by hand.
    Q_PROPERTY(QString startState READ startState CONSTANT)
public:
    explicit Platform(bool demo, QObject *parent = nullptr);

    bool reducedMotion() const { return m_reducedMotion; }
    qreal textScale() const { return m_textScale; }
    bool demo() const { return m_demo; }
    bool previewChrome() const { return qEnvironmentVariableIntValue("WILD_APP_PREVIEW") == 1; }
    QString startState() const { return qEnvironmentVariable("WILD_APP_STATE"); }

    // WILD_APP_GRAB=file.png saves the first window to that file after
    // WILD_APP_GRAB_DELAY ms (default 1500) and quits. Used to compare the
    // app with the design boards without a phone or a compositor.
    static void grabIfAsked(QQmlApplicationEngine &engine);

    // Emergency SOS's alarm: the chosen alarm sound (Settings > Sound) on
    // the alarm stream, over and over until stopped.
    Q_INVOKABLE void playAlarm();
    Q_INVOKABLE void stopAlarm();
    // The dial pad's own tone for a key (Settings > Sound > Dial pad tones),
    // heard on the phone while a number is typed; in a call the network's
    // tones go to the other end instead (Calls::sendTone).
    Q_INVOKABLE void playKeyTone(const QString &key);

private:
    void playAlarmOnce();
    bool m_reducedMotion = false;
    qreal m_textScale = 1.0;
    bool m_demo = false;
    bool m_alarm = false;
    QPointer<QProcess> m_alarmPlayer;
};
