// Privacy and security: the four protection switches, which change system
// services and so go through the polkit-authorised helper (see
// docs/decisions.md), and the per-app camera, microphone and location
// choices in the portal permission store.
#pragma once

#include <QObject>
#include <QProcess>
#include <QVariantList>

class Protection : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool usbLock READ usbLock NOTIFY changed)
    Q_PROPERTY(bool usbLockAvailable READ usbLockAvailable NOTIFY changed)
    Q_PROPERTY(bool restartWhenLocked READ restartWhenLocked NOTIFY changed)
    Q_PROPERTY(bool restartAvailable READ restartAvailable NOTIFY changed)
    // How long locked before the restart: 18 unless Settings chose another.
    Q_PROPERTY(int restartHours READ restartHours NOTIFY changed)
    Q_PROPERTY(bool privateWifiAddress READ privateWifiAddress NOTIFY changed)
    Q_PROPERTY(bool firewall READ firewall NOTIFY changed)
    Q_PROPERTY(bool firewallAvailable READ firewallAvailable NOTIFY changed)
    // Private DNS: off, auto (opportunistic DNS over TLS, the default),
    // cloudflare, quad9 or host; privateDnsHost for host.
    Q_PROPERTY(QString privateDns READ privateDns NOTIFY changed)
    Q_PROPERTY(QString privateDnsHost READ privateDnsHost NOTIFY changed)
    Q_PROPERTY(bool localDiscovery READ localDiscovery NOTIFY changed)
    // The SSH server (openssh-server's ssh.service), where it is installed.
    Q_PROPERTY(bool sshAvailable READ sshAvailable NOTIFY changed)
    Q_PROPERTY(bool sshServer READ sshServer NOTIFY changed)
    // Developer options > Administrator access: sudo for the phone's user.
    Q_PROPERTY(bool sudoAvailable READ sudoAvailable NOTIFY changed)
    Q_PROPERTY(bool adminAccess READ adminAccess NOTIFY changed)
    // The charger driver's stop level (charge_control_end_threshold), 100
    // when there is none; chargeLimitAvailable when the driver has one.
    Q_PROPERTY(bool chargeLimitAvailable READ chargeLimitAvailable NOTIFY changed)
    Q_PROPERTY(int chargeLimit READ chargeLimit NOTIFY changed)
    // Adaptive charging: 80% until shortly before the next alarm.
    Q_PROPERTY(bool adaptiveCharging READ adaptiveCharging NOTIFY changed)
    // What the USB port offers a computer (wild-usb): none, mtp, ptp,
    // tether or midi; usbAvailable when the port can act as a device.
    Q_PROPERTY(QString usbMode READ usbMode NOTIFY changed)
    Q_PROPERTY(bool usbAvailable READ usbAvailable NOTIFY changed)
    // The Type-C data role (host or device), empty without a port that swaps.
    Q_PROPERTY(QString usbRole READ usbRole NOTIFY changed)
    // Location from Wi-Fi and cell towers through BeaconDB (GeoClue).
    Q_PROPERTY(bool networkLocation READ networkLocation NOTIFY changed)
    Q_PROPERTY(bool helperAvailable READ helperAvailable CONSTANT)
    Q_PROPERTY(QString busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool allProtected READ allProtected NOTIFY changed)
    Q_PROPERTY(int permissionsRevision READ permissionsRevision NOTIFY permissionsChanged)
public:
    explicit Protection(QObject *parent = nullptr);

    bool usbLock() const { return m_usbLock; }
    bool usbLockAvailable() const { return m_usbAvail; }
    bool restartWhenLocked() const { return m_restart; }
    bool restartAvailable() const { return m_restartAvail; }
    int restartHours() const { return m_restartHours; }
    bool privateWifiAddress() const { return m_privateMac; }
    bool firewall() const { return m_firewall; }
    bool firewallAvailable() const { return m_firewallAvail; }
    bool helperAvailable() const;
    QString busy() const { return m_busy; }
    QString error() const { return m_error; }
    // A protection the phone does not have (no USBGuard while hardening is
    // rebuilt) is not reported as off; its row is hidden too.
    bool allProtected() const
    {
        return (m_usbLock || !m_usbAvail) && (m_restart || !m_restartAvail) && m_privateMac && m_firewall;
    }
    int permissionsRevision() const { return m_revision; }

    // what: usb-lock, restart-locked, private-mac, firewall, discovery, ssh.
    Q_INVOKABLE void set(const QString &what, bool on);
    // Turning on needs the PIN, which the helper checks itself.
    Q_INVOKABLE void setAdminAccess(bool on, const QString &pin);
    // Restart when locked after this many hours (8, 12, 18, 24 or 36), which
    // also turns it on.
    Q_INVOKABLE void setRestartHours(int hours);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setPrivateDns(const QString &mode, const QString &host = {});
    QString privateDns() const { return m_privateDns; }
    QString privateDnsHost() const { return m_privateDnsHost; }
    bool localDiscovery() const { return m_localDiscovery; }
    bool sshAvailable() const { return m_sshAvail; }
    bool sshServer() const { return m_ssh; }
    bool sudoAvailable() const { return m_sudoAvail; }
    bool adminAccess() const { return m_admin; }
    bool chargeLimitAvailable() const { return !m_chargeFile.isEmpty(); }
    int chargeLimit() const { return m_chargeLimit; }
    bool adaptiveCharging() const { return m_adaptive; }
    // 80 or 100.
    // 80, 100, or 0 for Adaptive.
    Q_INVOKABLE void setChargeLimit(int percent);
    QString usbMode() const { return m_usbMode; }
    bool usbAvailable() const { return m_usbDevice; }
    Q_INVOKABLE void setUsbMode(const QString &mode);
    QString usbRole() const { return m_usbRole; }
    Q_INVOKABLE void setUsbRole(const QString &role);
    bool networkLocation() const { return m_netloc; }
    Q_INVOKABLE void clearError();

    // resource: camera, microphone, location. Returns
    // [{ appId, value }] with value "allow", "ask" or "block".
    Q_INVOKABLE QVariantList appPermissions(const QString &resource) const;
    Q_INVOKABLE QString appPermission(const QString &resource, const QString &appId) const;
    Q_INVOKABLE void setAppPermission(const QString &resource, const QString &appId, const QString &value);

signals:
    void changed();
    void permissionsChanged();

private slots:
    void storeChanged();

private:
    static QString unitState(const QString &unit);

    bool m_usbLock = false;
    bool m_usbAvail = false;
    bool m_restart = false;
    bool m_restartAvail = false;
    int m_restartHours = 18;
    bool m_privateMac = false;
    bool m_firewall = false;
    bool m_firewallAvail = false;
    QString m_privateDns = QStringLiteral("auto");
    QString m_privateDnsHost;
    bool m_localDiscovery = false;
    bool m_ssh = false;
    bool m_sshAvail = false;
    bool m_sudoAvail = false;
    bool m_admin = false;
    QString m_chargeFile;
    int m_chargeLimit = 100;
    bool m_adaptive = false;
    QString m_usbMode = QStringLiteral("none");
    bool m_usbDevice = false;
    QString m_usbRole;
    bool m_netloc = false;
    void runHelper(const QString &busy, const QStringList &args, const QByteArray &input = {});
    QString m_busy;
    QString m_error;
    int m_revision = 0;
};
