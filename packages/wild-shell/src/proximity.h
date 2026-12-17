// The proximity sensor through iio-sensor-proxy: what covers the top of the
// phone, for a call held to the ear and a tap in a pocket. Read only while
// something needs it, so it costs nothing the rest of the time.
#pragma once

#include <QObject>
#include <QTimer>
#include <functional>

class Proximity : public QObject
{
    Q_OBJECT
public:
    explicit Proximity(QObject *parent = nullptr);

    bool available() const { return m_has; }
    bool near() const { return m_claims > 0 && m_near; }

    // Held while a call is active; near() and nearChanged follow it.
    void hold(bool on);
    // One reading, for a tap with the screen off: done(near) once the
    // sensor has answered, or with false if it does not within a moment.
    void check(std::function<void(bool)> done);

signals:
    void nearChanged();

private slots:
    void changed(const QString &iface, const QVariantMap &props, const QStringList &invalidated);

private:
    void claim();
    void readNow();
    void release();
    void answer(bool near);

    bool m_has = false;
    bool m_near = false;
    bool m_held = false;
    int m_claims = 0;
    // A fresh claim's first value is the sensor's, not the proxy's old one.
    bool m_fresh = false;
    QList<std::function<void(bool)>> m_waiting;
    QTimer m_deadline;
};
