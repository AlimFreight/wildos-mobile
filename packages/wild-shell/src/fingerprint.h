// Fingerprint unlock through fprintd's D-Bus API (net.reactivated.Fprint),
// and the sensor's place on the panel from the bridge's state file
// (packages/wildos-fingerprint, "What the shell needs").
//
// The lock screen calls start() while it wants a finger and stop() when the
// PIN wins, the phone unlocks or the screen goes dark: Claim, VerifyStart
// ("any"), and the VerifyStatus signal, restarted after each no-match. A
// D-Bus conversation, not PAM, so it stops at once when asked and reports
// every touch.
//
// While a capture is armed (state.json's op is auth or enroll, or a finger
// is still on the sensor, and for 500 ms after) a touch or click that
// starts inside the sensor's circle on one of the shell's full-screen
// windows (home, lock, panels) is taken here and reaches nothing: a finger
// held on the sensor must not open home's long-press menu, start a drag or
// type a digit. The shell's QML never sees it.
//
// While the on-screen keyboard covers the sensor, the file
// /run/wildos-fp-ui/inhibit/osk-$USER is kept fresh, so key taps over the
// sensor neither light its circle nor count as failed touches.
//
// With no fprintd, or no device (the emulator), available stays false and
// nothing else happens: no claims, no files, no filtering.
#pragma once

#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>

class KeyboardState;
class QWindow;

class Fingerprint : public QObject
{
    Q_OBJECT
    // fprintd lists a fingerprint device and the bridge has said where the
    // sensor is (it is running this boot), and has not refused to start.
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    // Fingers enrolled for the person running the shell.
    Q_PROPERTY(int enrolled READ enrolled NOTIFY enrolledChanged)
    // A verify is running (claimed and started).
    Q_PROPERTY(bool verifying READ verifying NOTIFY verifyingChanged)
    // The sensor, from state.json, in panel pixels (panelWidth x
    // panelHeight); hasSensor is false until the file has been read.
    Q_PROPERTY(bool hasSensor READ hasSensor NOTIFY sensorChanged)
    Q_PROPERTY(qreal sensorX READ sensorX NOTIFY sensorChanged)
    Q_PROPERTY(qreal sensorY READ sensorY NOTIFY sensorChanged)
    Q_PROPERTY(qreal sensorRadius READ sensorRadius NOTIFY sensorChanged)
    Q_PROPERTY(qreal panelWidth READ panelWidth NOTIFY sensorChanged)
    Q_PROPERTY(qreal panelHeight READ panelHeight NOTIFY sensorChanged)
    // idle, enroll or auth; a finger on the sensor (the panel's bright
    // circle is lit, so the shell's own spot hides).
    Q_PROPERTY(QString op READ op NOTIFY stateChanged)
    Q_PROPERTY(bool finger READ finger NOTIFY stateChanged)
    // The panel only brightens as a whole (the OnePlus 6T): the shell draws
    // the white spot the optical sensor sees the finger by, over everything,
    // while a finger is down.
    Q_PROPERTY(bool drawSpot READ drawSpot NOTIFY stateChanged)
    // The bridge refused to start (off-reason data-check): fingerprint is
    // unavailable, not broken.
    Q_PROPERTY(bool refused READ refused NOTIFY stateChanged)
public:
    explicit Fingerprint(KeyboardState *keyboard, QObject *parent = nullptr);

    bool available() const { return m_available && m_hasSensor && !m_refused; }
    int enrolled() const { return m_enrolled; }
    bool verifying() const { return m_phase == Verifying; }
    bool hasSensor() const { return m_hasSensor; }
    qreal sensorX() const { return m_x; }
    qreal sensorY() const { return m_y; }
    qreal sensorRadius() const { return m_r; }
    qreal panelWidth() const { return m_w; }
    qreal panelHeight() const { return m_h; }
    QString op() const { return m_op; }
    bool finger() const { return m_finger; }
    bool drawSpot() const { return m_drawSpot; }
    bool refused() const { return m_refused; }

    // Looks for the device and the enrolled fingers again.
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    // After the PIN unlocked the phone: clears the sensor's own lockout
    // through the bridge's RESETLOCKOUT. The helper checks the PIN itself,
    // so nothing else in the session can clear it. Runs once the shell has
    // let go of the device, as the bridge takes one client at a time.
    Q_INVOKABLE void resetLockout(const QString &pin);

    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void availableChanged();
    void enrolledChanged();
    void verifyingChanged();
    void sensorChanged();
    void stateChanged();
    void matched();
    void noMatch();
    // A touch that could not be read (too short, off centre): no attempt
    // was counted.
    void retry(const QString &why);
    // The sensor locked itself after too many attempts; PIN only.
    void lockedOut();
    // The device went away or failed: stop offering it.
    void failed();

private slots:
    void onVerifyStatus(const QString &result, bool done);

private:
    enum Phase { Idle, Claiming, Starting, Verifying, Stopping, Releasing };

    void setPhase(Phase phase);
    void claim();
    void verifyStart();
    void verifyStop(bool release);
    void release();
    void settle();
    void listEnrolled();
    void watchState();
    void readState();
    void updateInhibit();
    bool guarding() const;
    bool inSensor(QWindow *window, const QPointF &pos) const;
    void runReset();

    KeyboardState *m_keyboard = nullptr;
    QString m_user;
    QString m_device;
    bool m_available = false;
    int m_enrolled = 0;
    Phase m_phase = Idle;
    bool m_want = false;
    bool m_restart = false;
    QString m_pendingPin;

    QFileSystemWatcher m_watcher;
    QTimer m_reread;
    bool m_hasSensor = false;
    qreal m_x = 0, m_y = 0, m_r = 0, m_w = 0, m_h = 0;
    QString m_op = QStringLiteral("idle");
    bool m_finger = false;
    bool m_drawSpot = false;
    bool m_contact = false;
    QString m_last;
    bool m_refused = false;
    // Since the capture ended or the finger lifted: the guard holds 500 ms
    // more, for the finger still coming off the glass.
    QElapsedTimer m_released;

    QTimer m_inhibitTimer;
    QHash<QWindow *, QSet<int>> m_eatenTouches;
    QSet<QWindow *> m_eatenMouse;
};
