// Screen rotation for apps: the accelerometer (iio-sensor-proxy) says
// which way up the phone is, and the output's transform is set through
// wlr-output-management. Home, the lock screen and the panels stay
// portrait, as on Android; only an app in front turns.
//
// With rotation locked (the Rotate tile off, the default) the screen stays
// as it is and the shell offers a small rotate button instead (Screen table
// in docs/gestures.md); with it on, an app follows the phone.
#pragma once

#include <QHash>
#include <QObject>
#include <QtWaylandClient/QWaylandClientExtension>

#include "qwayland-wlr-output-management-unstable-v1.h"

class OutputHead;

class OutputManager
    : public QWaylandClientExtensionTemplate<OutputManager>,
      public QtWayland::zwlr_output_manager_v1
{
    Q_OBJECT
public:
    OutputManager();
    ~OutputManager() override;

    QList<OutputHead *> heads;
    uint32_t serial = 0;

signals:
    void changed();

protected:
    void zwlr_output_manager_v1_head(struct ::zwlr_output_head_v1 *head) override;
    void zwlr_output_manager_v1_done(uint32_t serial) override;
};

class Rotation : public QObject
{
    Q_OBJECT
    // The output can be turned (wlr-output-management is offered).
    Q_PROPERTY(bool available READ available NOTIFY changed)
    // The phone has an accelerometer.
    Q_PROPERTY(bool hasSensor READ hasSensor NOTIFY changed)
    // Which way up the phone is: "normal", "left-up", "right-up",
    // "bottom-up", or "" when unknown or flat.
    Q_PROPERTY(QString orientation READ orientation NOTIFY changed)
    // Which way the screen is drawn now, in the same terms.
    Q_PROPERTY(QString applied READ applied NOTIFY changed)
    // Set while an app is in front with the screen on: the sensor is only
    // claimed then, so it can sleep the rest of the time.
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY watchingChanged)
public:
    explicit Rotation(QObject *parent = nullptr);

    bool available() const;
    bool hasSensor() const { return m_hasSensor; }
    QString orientation() const { return m_orientation; }
    QString applied() const;
    bool watching() const { return m_watching; }
    void setWatching(bool on);
    // The motion gestures (lift to wake, flip to silence) want the sensor
    // too, with the screen off or a call ringing.
    void setMotionWatch(bool on);

    Q_INVOKABLE void rotateTo(const QString &orientation);
    // TestHooks only: as if the accelerometer said so.
    void setTestOrientation(const QString &orientation);

signals:
    void changed();
    void watchingChanged();

private slots:
    void sensorChanged(const QString &iface, const QVariantMap &props, const QStringList &invalidated);

private:
    void readSensor();
    void claim(bool on);

    OutputManager *m_outputs;
    bool m_hasSensor = false;
    bool m_watching = false;
    bool m_motion = false;
    bool m_claimed = false;
    QString m_orientation;
    // A transform asked for while the output was off (-1 for none).
    int m_pending = -1;
};
