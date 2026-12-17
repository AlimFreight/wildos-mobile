#pragma once

// Light or dark, as Telegram's apps do: following the system's colour
// scheme (the portal's org.freedesktop.appearance color-scheme) unless the
// person picks one with the moon in the side menu. Wild OS is dark unless
// it says otherwise, so "no preference" is dark.

#include <QDBusVariant>
#include <QObject>

class ThemeMode : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool dark READ dark NOTIFY changed)
    // system, light or dark
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY changed)
public:
    explicit ThemeMode(QObject *parent = nullptr);
    bool dark() const;
    QString mode() const { return m_mode; }
    void setMode(const QString &mode);

signals:
    void changed();

private slots:
    void settingChanged(const QString &ns, const QString &key, const QDBusVariant &value);

private:
    QString m_mode;
    int m_system = 0; // portal: 0 no preference, 1 dark, 2 light
};
