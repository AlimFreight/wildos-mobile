// Fingerprints, through fprintd's D-Bus API (net.reactivated.Fprint): the
// fingers enrolled, adding one (Claim, EnrollStart, the EnrollStatus
// signal), deleting one. fprintd knows fingers by name ("right-index-
// finger"); the names people give them ("Right thumb") are Wild OS's own,
// in ~/.config/wildos/fingerprints.conf.
//
// Shown only where the sensor works: fprintd lists a device and the
// fingerprint bridge has written its state file this boot (it is running)
// and has not refused to start (off-reason). On the emulator, or a phone
// whose sensor has no driver, available stays false and Settings shows no
// fingerprint screen at all.
//
// The sensor's place comes from the bridge's /run/wildos-fp-ui/state.json,
// which also says, after each accepted touch of an enrollment, how many
// more the sensor wants: that, not fprintd's fixed stage count, is the
// progress (a Pixel 6 enrollment takes about 40 touches).
#pragma once

#include <QFileSystemWatcher>
#include <functional>
#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

class Fingerprint : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    // [{finger, name}], in the order they were added.
    Q_PROPERTY(QVariantList fingers READ fingers NOTIFY fingersChanged)
    Q_PROPERTY(int maxFingers READ maxFingers CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool enrolling READ enrolling NOTIFY busyChanged)
    // 0 to 1 through an enrollment.
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
    // The sensor in panel pixels (panelWidth wide).
    Q_PROPERTY(qreal sensorX READ sensorX NOTIFY sensorChanged)
    Q_PROPERTY(qreal sensorY READ sensorY NOTIFY sensorChanged)
    Q_PROPERTY(qreal sensorRadius READ sensorRadius NOTIFY sensorChanged)
    Q_PROPERTY(qreal panelWidth READ panelWidth NOTIFY sensorChanged)
    // A finger is on the sensor: the panel's bright circle is lit.
    Q_PROPERTY(bool finger READ finger NOTIFY sensorChanged)
public:
    explicit Fingerprint(QObject *parent = nullptr);

    bool available() const { return !m_device.isEmpty() && m_hasSensor && !m_refused; }
    QVariantList fingers() const;
    int maxFingers() const { return 5; }
    bool busy() const { return m_step != Idle; }
    bool enrolling() const { return m_step == Enrolling; }
    qreal progress() const { return m_progress; }
    qreal sensorX() const { return m_x; }
    qreal sensorY() const { return m_y; }
    qreal sensorRadius() const { return m_r; }
    qreal panelWidth() const { return m_w; }
    bool finger() const { return m_fingerDown; }

    Q_INVOKABLE void refresh();
    // Starts an enrollment of the first free finger. enrollStatus follows
    // each touch, enrollFinished the end.
    Q_INVOKABLE void enroll();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void remove(const QString &finger);
    Q_INVOKABLE void rename(const QString &finger, const QString &name);
    Q_INVOKABLE QString name(const QString &finger) const;
    // The motion spec's haptics for setup, through feedbackd's wildos
    // theme as the shell plays them: "toggle" (H2, a touch taken),
    // "success" (H6, done), "error" (H7, a touch that filled nothing).
    Q_INVOKABLE void haptic(const QString &event);

signals:
    void availableChanged();
    void fingersChanged();
    void busyChanged();
    void progressChanged();
    void sensorChanged();
    // passed (a touch was taken), or why it was not: retry, short,
    // centre, remove.
    void enrollStatus(const QString &what);
    // ok, or why not: duplicate, full, failed.
    void enrollFinished(bool ok, const QString &why, const QString &finger);
    void removed(const QString &finger);

private slots:
    void onEnrollStatus(const QString &result, bool done);

private:
    enum Step { Idle, Working, Enrolling };

    void setStep(Step step);
    void claimThen(std::function<void()> next);
    void releaseThen(std::function<void()> next);
    void watchState();
    void readState();
    void setProgress(qreal p);

    QString m_user;
    QString m_device;
    QStringList m_enrolled;
    Step m_step = Idle;
    QString m_finger;
    int m_passed = 0;
    int m_stages = 20;
    int m_total = 0;
    qreal m_progress = 0;
    QSettings m_names;

    QFileSystemWatcher m_watcher;
    QTimer m_reread;
    bool m_hasSensor = false;
    bool m_refused = false;
    qreal m_x = 0, m_y = 0, m_r = 0, m_w = 0;
    bool m_fingerDown = false;
    QString m_op;
    int m_stateRemaining = -1;
    int m_remaining = -1;
};
