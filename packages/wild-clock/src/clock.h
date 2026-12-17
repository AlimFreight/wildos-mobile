// Clock's side of the schedule (schedule.h) for QML, and the ringing:
// the alarm sound on the alarm stream (so silent mode does not hush it), at
// the alarm volume from Settings, with the alarm vibration through feedbackd
// (Settings > Sound > Vibration > Alarms applies there).
#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QVariantList>

class Clock : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList alarms READ alarms NOTIFY changed)
    // The running timer's end, ms since 1970; 0 with none.
    Q_PROPERTY(double timerEnd READ timerEnd NOTIFY changed)
    Q_PROPERTY(int timerSeconds READ timerSeconds NOTIFY changed)
    Q_PROPERTY(bool ringing READ ringing NOTIFY ringingChanged)
public:
    explicit Clock(QObject *parent = nullptr);
    ~Clock() override;

    QVariantList alarms() const { return m_alarms; }
    double timerEnd() const { return m_timerEnd; }
    int timerSeconds() const { return m_timerSeconds; }
    bool ringing() const { return m_ringing; }

    // days: 1 (Monday) to 7; none rings once.
    Q_INVOKABLE QString addAlarm(int hour, int minute, const QVariantList &days, const QString &label);
    Q_INVOKABLE void updateAlarm(const QString &id, int hour, int minute, const QVariantList &days, const QString &label);
    Q_INVOKABLE void removeAlarm(const QString &id);
    Q_INVOKABLE void setAlarmOn(const QString &id, bool on);
    Q_INVOKABLE QVariantMap alarm(const QString &id) const;
    // "Rings in 7 h 12 min", for a moment after an alarm is set.
    Q_INVOKABLE QString ringsIn(const QString &id) const;

    Q_INVOKABLE void startTimer(int seconds);
    Q_INVOKABLE void cancelTimer();

    Q_INVOKABLE void snooze(const QString &id, int minutes);
    Q_INVOKABLE void startRinging();
    Q_INVOKABLE void stopRinging();

signals:
    void changed();
    void ringingChanged();

private:
    void reload();
    void edit(const std::function<void(QJsonObject &)> &change);
    void playOnce();
    void vibrate(bool on);

    QVariantList m_alarms;
    double m_timerEnd = 0;
    int m_timerSeconds = 0;
    QFileSystemWatcher m_watch;
    QTimer m_debounce;
    bool m_ringing = false;
    QPointer<QProcess> m_player;
    QTimer m_giveUp;
};
