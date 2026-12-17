// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "leap.h"

#include <QLocalSocket>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QVariantList>

// The app's side of the VPN. The tunnel itself belongs to the system:
// NetworkManager runs it, so it stays up when this app is closed or frozen
// and the shell's status shows it. The app reaches NetworkManager only
// through the runtime's broker ("vpn" permission, proposed for platform
// level 2 in docs/platform.md), which shows the person Android's VPN
// consent prompt once and lets the app touch only the connections it made.
class Vpn : public QObject
{
    Q_OBJECT
    // The platform can run VPNs for apps (the broker knows "vpn").
    Q_PROPERTY(bool supported READ supported NOTIFY changed)
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    // off, connecting, on, disconnecting
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString activeUuid READ activeUuid NOTIFY changed)
    Q_PROPERTY(QString selected READ selected WRITE setSelected NOTIFY changed)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY changed)
    Q_PROPERTY(bool alwaysOn READ alwaysOn NOTIFY changed)
    Q_PROPERTY(bool lockdown READ lockdown NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // Riseup
    Q_PROPERTY(QString riseupUuid READ riseupUuid NOTIFY changed)
    Q_PROPERTY(QVariantList locations READ locations NOTIFY changed)
    Q_PROPERTY(QString location READ location NOTIFY changed)
    Q_PROPERTY(QString locationName READ locationName NOTIFY changed)
    Q_PROPERTY(QString certExpires READ certExpires NOTIFY changed)
    Q_PROPERTY(bool downloadsAvailable READ downloadsAvailable CONSTANT)

public:
    explicit Vpn(QObject *parent = nullptr);

    bool supported() const { return m_supported; }
    bool checking() const { return m_checking; }
    QString state() const { return m_state; }
    QString activeUuid() const { return m_activeUuid; }
    QString selected() const;
    void setSelected(const QString &uuid);
    QVariantList profiles() const { return m_profiles; }
    bool alwaysOn() const { return !m_alwaysOnUuid.isEmpty(); }
    bool lockdown() const { return m_lockdown; }
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }
    QString riseupUuid() const;
    QVariantList locations() const;
    QString location() const;
    QString locationName() const;
    QString certExpires() const;
    bool downloadsAvailable() const;

    Q_INVOKABLE void toggle();
    Q_INVOKABLE void addRiseup();
    Q_INVOKABLE void setLocation(const QString &key);
    Q_INVOKABLE QVariantList configFiles() const;
    // Returns what the file holds, for the confirmation sheet.
    Q_INVOKABLE QVariantMap inspect(const QString &text, const QString &fileName) const;
    Q_INVOKABLE QString readFile(const QString &path) const;
    Q_INVOKABLE void importConfig(const QString &text, const QString &name);
    Q_INVOKABLE void remove(const QString &uuid);
    Q_INVOKABLE void setAlwaysOn(bool on, bool lockdown);
    Q_INVOKABLE void clearError() { setError({}); }
    Q_INVOKABLE void openDonate();

signals:
    void changed();
    void imported(const QString &uuid, const QString &name);

private:
    void setError(const QString &e);
    void setBusy(bool b);
    void probe();
    void watch();
    void apply(const QJsonObject &status);
    void request(QJsonObject req, const std::function<void(const QJsonObject &)> &done);
    void withPermission(const std::function<void()> &then);
    void connectUuid(const QString &uuid);
    // Riseup: certificate fresh, configuration for the chosen place imported.
    void prepareRiseup(const std::function<void(QString uuid)> &then);
    void importRiseup(const std::function<void(QString uuid)> &then);
    QString riseupDir() const;

    bool m_supported = false;
    bool m_checking = true;
    bool m_busy = false;
    bool m_granted = false;
    QString m_state = QStringLiteral("off");
    QString m_activeUuid;
    QString m_error;
    QVariantList m_profiles;
    QString m_alwaysOnUuid;
    bool m_lockdown = false;
    QLocalSocket m_watch;
    QByteArray m_buffer;
    QNetworkAccessManager m_net;
    leap::Client *m_riseup = nullptr;
    std::optional<leap::Service> m_service;
    QStringList m_recommended;
};
