// Physical switches the compositor does not pass on: a ringer slider
// (ABS_SND_PROFILE, the OnePlus 6T's alert slider) sets the ringer, and a lid
// switch (SW_LID, a flip cover over the 6T's hall sensor) turns the screen
// off and on. Found by what a device reports, so a phone without them has
// nothing here.
#pragma once

#include <QList>
#include <QObject>

class Power;
class QSocketNotifier;
class System;

class HardwareSwitches : public QObject
{
    Q_OBJECT
public:
    HardwareSwitches(System *system, Power *power, QObject *parent = nullptr);
    ~HardwareSwitches() override;

private:
    void open(const QString &node);
    void readEvents(int fd);
    void soundProfile(int value);
    void lid(bool closed);

    System *m_system;
    Power *m_power;
    QList<int> m_fds;
    QList<QSocketNotifier *> m_notifiers;
};
