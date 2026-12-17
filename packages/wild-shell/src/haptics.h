// Haptic feedback, through feedbackd: the seven events of the motion and
// haptics spec (polish doc, H1 to H7). Each is its own feedbackd event in
// the wildos theme (data/feedbackd/wildos.json), so its feel is tuned there,
// in one place, and per phone by the device theme it inherits.
//
//   tick()        H1  a key goes down, a slider passes a step, a wheel lands
//   toggle()      H2  a switch or a quick settings tile changes state
//   threshold()   H3  a swipe passes the point where letting go commits it
//   crossed(past)     threshold() going over, a lighter pulse coming back
//   lift()        H4  a long press opens its menu, an icon lifts to move
//   edge()        H5  a slider reaches an end, a list hits its end hard
//   success()     H6  the phone unlocks, a code is accepted
//   error()       H7  a wrong PIN, a failed action
//
// Apple's rule: only for a change of state or a threshold, never a plain
// tap, a scroll or a screen opening. Call these from the animation step
// that shows the change, not from the input handler, so the pulse lands on
// the same frame as what it belongs to.
//
// Every event goes with feedbackd's "quiet" profile as a hint, so it only
// ever vibrates, never plays a sound, and feedbackd's own profile (the
// ringer switch: full, quiet, silent) still wins: in silent there is none.
// Calls are fire and forget; nothing waits on feedbackd.
#pragma once

#include <QElapsedTimer>
#include <QObject>

class GSetting;
class QSettings;

class Haptics : public QObject
{
    Q_OBJECT
    // False in silent, or on a phone without feedbackd.
    Q_PROPERTY(bool enabled READ enabled NOTIFY enabledChanged)
public:
    explicit Haptics(QObject *parent = nullptr);

    bool enabled() const;

    Q_INVOKABLE void tick();
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void threshold();
    Q_INVOKABLE void crossed(bool past);
    Q_INVOKABLE void lift();
    Q_INVOKABLE void edge();
    Q_INVOKABLE void success();
    Q_INVOKABLE void error();

    // Settings > Sound and vibration (style.conf haptics/* and sounds/*):
    // Touch feedback gates the shell's own events here; the rest go into
    // the user's feedbackd theme, written from the shell's (applyTheme).
    void reload();

signals:
    void enabledChanged();

private:
    void trigger(const char *event, bool always = false);

    void applyTheme(const QSettings &s);

    GSetting *m_profile = nullptr;
    QElapsedTimer m_last;
    bool m_touch = true;
    bool m_touchSound = false;
    void touchSound();
};
