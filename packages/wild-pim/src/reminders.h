// Event reminders as the shell's notifications. One timer, set for the next
// reminder due (or six hours, whichever is sooner), so the service wakes
// only when it has something to say. After a suspend or a clock change it
// looks back and shows what it missed in the last hour, once.
#pragma once

#include <QObject>
#include <QTimer>

class Reminders : public QObject
{
    Q_OBJECT
public:
    explicit Reminders(QObject *parent = nullptr);

public slots:
    void check();

private slots:
    void prepareForSleep(bool sleeping);

private:
    void notify(const QVariantMap &r);
    QTimer m_timer;
    QTimer m_settle;
    qint64 m_checkedUntil = 0;
};
