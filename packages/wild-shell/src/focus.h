// Focus (Settings > Digital wellbeing > Focus): the apps chosen as
// distracting are paused while it is on, by hand or on its schedule. A
// paused app does not open (a notice says why) and its notifications come
// in silent. All of it from shell.conf:
//
//   focus/on        on by hand
//   focus/apps      the distracting apps (desktop ids)
//   focus/schedule  none, weekdays (Monday to Friday, 9:00 to 17:00) or custom
//   focus/from, focus/to   the custom hours, HH:MM (in style.conf, where
//                          Settings' time picker keeps them)
#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>

class NotificationModel;

class FocusMode : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)
public:
    explicit FocusMode(NotificationModel *notifications, QObject *parent = nullptr);

    bool active() const { return m_active; }
    Q_INVOKABLE bool paused(const QString &app) const;
    // Says an app was not opened because Focus has it paused.
    Q_INVOKABLE void tellPaused(const QString &app, const QString &name);

    static FocusMode *instance();

signals:
    void changed();

private:
    void reload();

    NotificationModel *m_notifications;
    bool m_active = false;
    QStringList m_apps;
    QTimer m_tick;
};
