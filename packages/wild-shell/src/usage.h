// Screen time: how long each app is in front with the screen on, per day,
// and when each app was last opened. For Settings > Digital wellbeing >
// Screen time and Apps > Unused apps, nothing else; it stays on the phone.
//
//   ~/.local/state/wildos/usage/YYYY-MM-DD.ini   [apps] ID=seconds
//   ~/.local/state/wildos/usage/last-used.ini    [apps] ID=ISO time
//
// Days older than 30 are deleted.
#pragma once

#include <QDateTime>
#include <QObject>
#include <QTimer>

class PerfState;
class Power;

class UsageLog : public QObject
{
    Q_OBJECT
public:
    UsageLog(PerfState *perf, Power *power, QObject *parent = nullptr);

private:
    void update();
    void flush();

    PerfState *m_perf;
    Power *m_power;
    QString m_app;
    QDateTime m_since;
    QTimer m_flush;
};
