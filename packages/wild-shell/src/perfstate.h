// The shell's half of wildos-perfd's interface (docs/performance.md): one
// small file, $XDG_RUNTIME_DIR/wildos/perf-state, saying which app is on
// screen, whether the screen is on, and which apps must keep running in the
// background. Written whenever one of those changes, never on a timer.
#pragma once

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>

class AppModel;
class Calls;
class Media;
class Power;
class QWindow;
class ScreenSaver;
class ToplevelModel;

class PerfState : public QObject
{
    Q_OBJECT
    // The app on screen as perfd names it (its desktop id), empty for home,
    // the lock screen and recent apps.
    Q_PROPERTY(QString foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QStringList keep READ keep NOTIFY changed)
    // Set by the shell's QML while recent apps cover the screen: the app
    // behind them is not in use and may be frozen like any other.
    Q_PROPERTY(bool recentsShowing READ recentsShowing WRITE setRecentsShowing NOTIFY changed)
public:
    explicit PerfState(QObject *parent = nullptr);

    QString foreground() const { return m_foreground; }
    QStringList keep() const { return m_keep; }
    bool recentsShowing() const { return m_recents; }
    void setRecentsShowing(bool on);

    // The shell is bringing an app to the front (the launch animation has
    // started): perfd thaws it now, so it can draw by the time the
    // animation ends. Takes a desktop id or a window app id.
    Q_INVOKABLE void opening(const QString &appId);

    // Inputs, from the window list, lock, home and the power policy.
    void setActiveApp(const QString &desktopId);
    void setLocked(bool locked);
    void setHomeShown(bool shown);
    void setScreenOn(bool on);
    void setKeep(const QStringList &ids);

    // Wires the inputs: the window on top, lock, screen, and the apps kept
    // running (the one playing, the one with a call).
    void follow(AppModel *apps, ToplevelModel *windows, ScreenSaver *screensaver, Power *power,
                Media *media, Calls *calls);

    // Follows the visibility of the shell's home window ("wild-shell home"),
    // which Main.qml shows exactly when home is on screen.
    void watchWindows();

signals:
    void changed();

private:
    void update();
    void write();

    QString m_active;
    bool m_locked = true;
    bool m_home = true;
    bool m_recents = false;
    bool m_screenOn = true;
    QString m_foreground;
    QStringList m_keep;
    QString m_written;
    QTimer m_write;
    QPointer<QWindow> m_homeWindow;
    AppModel *m_apps = nullptr;
    QString m_opening;
    QTimer m_openingTimeout;
};
