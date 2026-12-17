#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>

class GSetting;

// The shell's sounds (Settings > Sound and vibration, style.conf sounds/*).
// A notification plays the chosen sound itself, at the Ring and
// notifications volume, quieter for a burst from one app (Notification
// cooldown), and vibrates through feedbackd. Charging and the lock sound
// are feedbackd events whose sounds the shell's theme supplies (Haptics).
// Nothing plays unless feedbackd's profile, the ringer, is "full".
class Sounds : public QObject
{
    Q_OBJECT
public:
    explicit Sounds(QObject *parent = nullptr);

    void notification(const QString &app, bool suppressSound);
    Q_INVOKABLE void charging();
    Q_INVOKABLE void locked();

private:
    bool ringing() const;
    void trigger(const QString &event, const QString &profile = {});

    GSetting *m_profile = nullptr;
    struct Burst {
        QElapsedTimer last;
        int count = 0;
    };
    QHash<QString, Burst> m_bursts;
};
