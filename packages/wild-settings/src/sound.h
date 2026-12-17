// Sound and vibration: the default output's volume and mute through
// WirePlumber (wpctl), and the ring mode through feedbackd's profile
// (full: ring and vibrate, quiet: vibrate only, silent).
#pragma once

#include <QObject>
#include <QProcess>
#include <QTimer>

class Sound : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(int volume READ volume NOTIFY changed)
    Q_PROPERTY(bool muted READ muted NOTIFY changed)
    Q_PROPERTY(QString outputName READ outputName NOTIFY changed)
    Q_PROPERTY(bool hasRingMode READ hasRingMode NOTIFY changed)
    Q_PROPERTY(QString ringMode READ ringMode NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
public:
    explicit Sound(QObject *parent = nullptr);

    bool available() const { return m_available; }
    int volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    QString outputName() const { return m_output; }
    bool hasRingMode() const { return !m_ringMode.isEmpty(); }
    QString ringMode() const { return m_ringMode; }
    QString summary() const;

    Q_INVOKABLE void setVolume(int percent);
    // Accessibility > Audio adjustments.
    Q_INVOKABLE int balance() const;
    Q_INVOKABLE void setBalance(int balance);
    Q_INVOKABLE bool mono() const;
    Q_INVOKABLE void setMono(bool on);
    Q_INVOKABLE void setMuted(bool on);
    // full, quiet or silent.
    Q_INVOKABLE void setRingMode(const QString &mode);
    Q_INVOKABLE void refresh();

signals:
    void changed();

private:
    void applyVolume();
    bool m_available = false;
    int m_volume = 0;
    bool m_muted = false;
    QString m_output;
    QString m_ringMode;
    QTimer m_poll;
    qint64 m_lastSet = 0;
};
