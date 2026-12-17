// Screen timeout, screen off, suspend and the power key (behaviour spec,
// "Lock states" and "Hardware buttons"):
//
//   awake -> (no input for the timeout less the dim time) -> dimmed
//   dimmed -> (5 s, 3 s for the short timeouts) -> fades to black, off
//   off, unlocked -> (the grace period, power/lockAfter) -> locked
//   screen off -> (10 s, nothing keeping it awake) -> suspended (s2idle)
//
// Waking within the grace period skips the PIN. The lock screen goes dark
// after 10 s without a touch; the PIN pad has its own 15 s, after which the
// lock screen's 10 s start. Input while dimmed undims, and that first
// touch reaches no app (Main.qml's dim layer takes it).
//
// The power key:
//
//   press           screen off and locked at once (the grace period
//                   instead with power/powerKeyLocks off), or on to the
//                   lock screen; closes the power menu; silences a
//                   ringing call, and a second press declines it
//   hold (500 ms)   the power menu, the moment the hold is reached
//   double press    the camera, over the lock screen if locked
//   with volume down  a screenshot
//
// Tap to wake (power/tapToWake, on by default): a touch controller that
// scans while the panel is off reports a tap as KEY_WAKEUP (XF86WakeUp),
// which turns the screen on to the lock screen, as a power press does,
// and never unlocks or opens anything. The tap itself reaches nothing.
//
// The volume keys: with the screen off they only change the volume of
// media that is playing and leave the screen off; otherwise nothing, so a
// pocket cannot change the ringer. Either key silences a ringing call.
// Held, a key repeats every 80 ms after the first 400 ms. Volume down
// waits 150 ms for the power key before it steps, as Android's key
// combinations do, so a screenshot never also steps the volume.
//
// An idle inhibitor (a video, an app holding the screen on through
// org.freedesktop.ScreenSaver or zwp_idle_inhibit, both of which reach
// gnome-session) stops the timeout. A call, music playing or the charger
// stop the suspend. While the screen is off the shell does nothing at all:
// the compositor draws nothing so Qt asks for no frames, and every timer of
// the shell's own is stopped.
#pragma once

#include <QDBusUnixFileDescriptor>
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QSettings>
#include <QStringList>
#include <QTimer>

class Calls;
class Rotation;
class Proximity;
class GSetting;
class IdleNotification;
class IdleNotifier;
class KeyGrabber;
class Media;
class OutputPowerManager;
class ScreenSaver;
class ShellState;
class System;
class WindowControl;

class Power : public QObject
{
    Q_OBJECT
    // False while the display is off. Bind QML timers to it.
    Q_PROPERTY(bool screenOn READ screenOn NOTIFY screenOnChanged)
    // The last seconds before the screen goes off. On phones without a
    // backlight the shell can show this itself.
    Q_PROPERTY(bool dimmed READ dimmed NOTIFY dimmedChanged)
    // Seconds without input before the screen goes off; 0 is never.
    Q_PROPERTY(int screenTimeout READ screenTimeout NOTIFY screenTimeoutChanged)
    // Something is holding the screen on.
    Q_PROPERTY(bool inhibited READ inhibited NOTIFY inhibitedChanged)
    // Desktop or app ids (as gnome-session has them) of apps holding the
    // screen on or the phone awake.
    Q_PROPERTY(QStringList inhibitingApps READ inhibitingApps NOTIFY inhibitingAppsChanged)
    // The 250 ms fade to black before the screen goes off. Main.qml draws
    // the black, and lifts it again once the screen is back on.
    Q_PROPERTY(bool fading READ fading NOTIFY fadingChanged)
    // Settings > Display > Always show time and info: with the screen off
    // the panel stays on, as dim as it goes, under the always-on face.
    Q_PROPERTY(bool aod READ aod NOTIFY aodChanged)
    // Set by the lock screen while its PIN pad is up, and by the power
    // menu while it shows: both change what the keys and timeouts do.
    Q_PROPERTY(bool pinPadShown READ pinPadShown WRITE setPinPadShown NOTIFY pinPadShownChanged)
    Q_PROPERTY(bool powerMenuShown READ powerMenuShown WRITE setPowerMenuShown NOTIFY powerMenuShownChanged)
    // The camera's viewfinder is in front: the screen stays on, as it does
    // through a call.
    Q_PROPERTY(bool cameraInFront READ cameraInFront WRITE setCameraInFront NOTIFY cameraInFrontChanged)
    // power/pinToPowerOff: Power off and Restart from the locked power
    // menu ask for the PIN first.
    Q_PROPERTY(bool pinToPowerOff READ pinToPowerOff NOTIFY settingsChanged)
    // The PIN's length as Settings last set it (0 if it never did), and
    // whether a PIN of 6 or more digits checks itself (lock/autoConfirm).
    Q_PROPERTY(int pinLength READ pinLength NOTIFY settingsChanged)
    // Settings > Security > Screen lock: pin, password or pattern.
    Q_PROPERTY(QString lockType READ lockType NOTIFY settingsChanged)
    Q_PROPERTY(bool pinAutoConfirm READ pinAutoConfirm NOTIFY settingsChanged)
    // Settings' Fingerprint page: a finger unlocks the phone
    // (fingerprint/unlock), and the lock screen shows where the sensor is
    // (fingerprint/showSensor). Both on by default.
    Q_PROPERTY(bool fingerprintUnlock READ fingerprintUnlock NOTIFY settingsChanged)
    Q_PROPERTY(bool fingerprintShowSensor READ fingerprintShowSensor NOTIFY settingsChanged)
    // This start is in safe mode: apps from the Store stay off until the
    // next restart.
    Q_PROPERTY(bool safeMode READ safeMode CONSTANT)
public:
    Power(System *system, ScreenSaver *screensaver, Media *media, Calls *calls,
          ShellState *shellState, QObject *parent = nullptr);
    ~Power() override;

    bool screenOn() const { return m_screenOn; }
    bool dimmed() const { return m_dimmed; }
    int screenTimeout() const;
    bool inhibited() const { return m_inhibited; }
    QStringList inhibitingApps() const { return m_inhibitingApps; }
    bool fading() const { return m_fading; }
    bool pinPadShown() const { return m_pinPadShown; }
    void setPinPadShown(bool shown);
    bool powerMenuShown() const { return m_powerMenuShown; }
    void setPowerMenuShown(bool shown);
    bool cameraInFront() const { return m_cameraInFront; }
    void setCameraInFront(bool front);
    bool pinToPowerOff() const;
    int pinLength() const { return m_settings.value("lock/pinLength", 0).toInt(); }
    QString lockType() const { return m_settings.value("lock/type", QStringLiteral("pin")).toString(); }
    bool pinAutoConfirm() const { return m_settings.value("lock/autoConfirm", true).toBool(); }
    bool fingerprintUnlock() const { return m_settings.value("fingerprint/unlock", true).toBool(); }
    bool fingerprintShowSensor() const { return m_settings.value("fingerprint/showSensor", true).toBool(); }
    bool safeMode() const { return m_safeMode; }

    // What the power key does: off and locked, or on to the lock screen.
    Q_INVOKABLE void togglePower();
    Q_INVOKABLE void turnScreenOff();
    Q_INVOKABLE void turnScreenOn();
    // The accelerometer, for the motion gestures in Settings: Lift to wake
    // (and Lift to check phone, the same here) and Flip to silence.
    void setRotation(Rotation *rotation);
    bool aod() const { return m_aod; }

    // The power menu's actions, through logind.
    Q_INVOKABLE void powerOff();
    Q_INVOKABLE void restart();
    // Restart into safe mode: the next start leaves Store apps off.
    Q_INVOKABLE void restartSafeMode();
    // The right PIN was typed: the 48 hour rule counts from here. Its
    // length is kept if Settings has not said it (an older setup).
    Q_INVOKABLE void pinUsed(int length = 0);
    // 48 hours or more since the PIN was last typed: a finger is refused
    // until it is typed again.
    Q_INVOKABLE bool pinTooOld() const { return pinRequiredRegardless(); }
    // A notification arrived: the screen comes on, locked, for 8 s, if
    // power/wakeForNotifications allows it.
    void notificationArrived();
    // The camera in front takes a volume key as its shutter
    // (wild-camera's VolumeKey on D-Bus); if it declines, volumeKey is
    // emitted after all.
    Q_INVOKABLE void cameraVolumeKey(const QString &appId, int direction);
    // Camera, or with secure the camera that runs over the lock screen and
    // shows only what it takes (wild-camera --secure).
    Q_INVOKABLE void openCamera(bool secure);
    // The emergency dialer (wild-phone --emergency), over the lock screen too.
    Q_INVOKABLE void openEmergency();
    // The camera shortcuts' app: the default for x-scheme-handler/x-wildos-camera
    // (Settings > Apps > Default apps), else Wild OS Camera. A desktop id.
    Q_INVOKABLE QString defaultCameraApp() const;

    // Double-tap with the screen off wakes it (wild-compositor's
    // wake_double_tap), unless power/doubleTapWake is off.
    void setWindowControl(WindowControl *windowControl);

signals:
    void screenOnChanged();
    void dimmedChanged();
    void screenTimeoutChanged();
    void inhibitedChanged();
    void inhibitingAppsChanged();
    void fadingChanged();
    void aodChanged();
    void pinPadShownChanged();
    void powerMenuShownChanged();
    void cameraInFrontChanged();
    void settingsChanged();
    // After a suspend: clocks and anything else that counted time should
    // catch up.
    void resumed();
    // Held 500 ms: show the power menu.
    void powerMenuRequested();
    // Pressed twice within 300 ms: open the camera.
    void cameraRequested();
    // Power and volume down together.
    void screenshotRequested();
    // A volume key step for the volume bar: +1, -1 or 0 (mute). repeat is
    // true for the steps of a held key.
    void volumeKey(int direction, bool repeat);
    // Pressed while the power menu shows: close it.
    void powerMenuCloseRequested();
    // The camera did not take the volume key: it is a volume step after all.
    void cameraDeclinedVolume(int direction);
    // The screen came on for a tap (KEY_WAKEUP, or any input on emulator
    // images): the touch that follows straight away is the same tap, and
    // goes nowhere.
    void tapWoke();

private slots:
    void prepareForSleep(bool start);
    void inhibitorsChanged();

private:
    void rearmIdle();
    void idled();
    void active();
    void setDimmed(bool on);
    void goOff();
    // The fade to black, then the screen off. lockNow: locked as it goes
    // off; otherwise the grace period starts.
    void fadeOff(bool lockNow);
    void finishOff();
    void cancelFade();
    // Locks if the grace period has run out. Timers stand still in a
    // suspend, so this goes by the boot clock.
    void checkGrace();
    bool pinRequiredRegardless() const;
    static qint64 bootMs();
    int lockAfterMs() const;
    void volumeStep(int direction, bool repeat);
    bool ringingCall() const;
    void silenceOrDecline(bool decline);
    void setScreen(bool on);
    QString suspendBlocker() const;
    void considerSuspend();
    void suspend();
    void takePowerKey();
    void readSettings();
    static int powerKeyWakeups();
    void powerPressed();
    void powerReleased();
    void tapToWake();
    void applyTapToWake();
    bool keyFilter(const QString &name, bool pressed);
    void screenOffByKey();
    void publishCapabilities();
    void readInhibitingApps();

    System *m_system;
    ScreenSaver *m_screensaver;
    Media *m_media;
    Calls *m_calls;
    // Five presses within SosWindowMs start Emergency SOS.
    QElapsedTimer m_sosWindow;
    int m_sosPresses = 0;
    static constexpr int SosWindowMs = 3000;
    Proximity *m_proximity;
    Rotation *m_rotation = nullptr;
    bool m_aod = false;
    QString m_lastOrientation;
    void updateMotionWatch();
    void orientationChanged();
    // The screen is off because a call is held to the ear.
    bool m_earBlank = false;
    ShellState *m_shellState;
    IdleNotifier *m_idle = nullptr;
    OutputPowerManager *m_output = nullptr;
    QPointer<IdleNotification> m_watch;
    KeyGrabber *m_keys = nullptr;
    GSetting *m_idleDelay = nullptr;
    QSettings m_settings;
    // wild-shell.conf, where the lock screen keeps its own state.
    QSettings m_lockState;
    WindowControl *m_windowControl = nullptr;

    bool m_screenOn = true;
    bool m_dimmed = false;
    bool m_idleNow = false;
    bool m_inhibited = false;
    bool m_suspendInhibited = false;
    QStringList m_inhibitingApps;
    int m_inhibitorRead = 0;
    bool m_suspending = false;
    int m_watchMs = 0;
    QTimer m_offTimer;
    QTimer m_suspendTimer;
    QDBusUnixFileDescriptor m_powerKeyLock;
    int m_wakeupsBefore = -1;
    // Emulator images only (WILD_WAKE_ON_INPUT=1, set in the qemu device
    // overlays): the VM window has no power key, so any touch, pointer or
    // key wakes a screen that has gone off. Phones wake by the power key.
    const bool m_wakeOnInput = qEnvironmentVariable("WILD_WAKE_ON_INPUT") == "1";
    QElapsedTimer m_wokeByInput;
    QElapsedTimer m_wokeByKey;

    bool m_powerHeld = false;
    // This press has done its job (woke the screen, opened the menu, took a
    // screenshot): letting go does nothing.
    bool m_powerUsed = false;
    QElapsedTimer m_lastPress;
    QTimer m_holdTimer;
    bool m_volumeDownHeld = false;
    QTimer m_volumeDownDelay;
    // The volume key held now (+1 or -1), and its repeat.
    int m_volumeHeld = 0;
    QTimer m_volumeRepeat;
    // A volume key with the screen off: on emulator images the input that
    // carries it must not also wake the screen.
    QElapsedTimer m_volumeWhileOff;
    QTimer m_wakeByInput;
    bool m_fading = false;
    bool m_lockAfterFade = false;
    // The fade is the timeout's, which a touch can still call off.
    bool m_fadeByTimeout = false;
    QTimer m_fadeTimer;
    // The grace period: a wake before this boot clock time skips the PIN.
    qint64 m_graceUntil = 0;
    QTimer m_graceTimer;
    bool m_pinPadShown = false;
    bool m_powerMenuShown = false;
    bool m_cameraInFront = false;
    bool m_callKeepsOn = false;
    // A notification lit the screen: it goes dark again after 8 s.
    bool m_notificationWake = false;
    // The ringing call was silenced by a key; the next power press declines.
    bool m_ringSilenced = false;
    bool m_safeMode = false;
    int m_tapToWakeWritten = -1;
    // A press turns the screen off at once but locks a moment later, so a
    // second press (the camera) finds the phone as it was.
    QTimer m_lockAfterKey;
};
