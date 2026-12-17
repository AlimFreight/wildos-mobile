// The pull-down's tiles that System does not already cover, and which tiles
// go where (EditControls board). Everything is read and changed through
// the system's own services, asynchronously:
//   Aeroplane    gnome-settings-daemon's rfkill plugin (AirplaneMode)
//   Data         NetworkManager's WwanEnabled, offered when ModemManager
//                has a modem
//   Saver        power-profiles-daemon's power-saver profile
//   Night light  org.gnome.settings-daemon.plugins.color night-light-enabled
// A tile whose service or hardware is missing reports has... false and the
// shell shows it dimmed.
//
// The layout is kept in ~/.config/wildos/shell.conf (docs/settings-keys.md):
// controls/firstPull and controls/expanded, lists of tile ids in order;
// every other known tile is Available.
#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantMap>

class GSetting;

class QuickSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool airplane READ airplane WRITE setAirplane NOTIFY changed)
    Q_PROPERTY(bool hasAirplane READ hasAirplane NOTIFY changed)
    Q_PROPERTY(bool mobileData READ mobileData WRITE setMobileData NOTIFY changed)
    Q_PROPERTY(bool hasMobileData READ hasMobileData NOTIFY changed)
    // The first modem's signal: bars 0 to 4, its radio ("LTE", "5G"), and
    // no service (no SIM, not registered) for the cross.
    Q_PROPERTY(int signalLevel READ signalLevel NOTIFY changed)
    Q_PROPERTY(QString network READ network NOTIFY changed)
    Q_PROPERTY(bool noService READ noService NOTIFY changed)
    Q_PROPERTY(bool powerSaver READ powerSaver WRITE setPowerSaver NOTIFY changed)
    Q_PROPERTY(bool hasPowerSaver READ hasPowerSaver NOTIFY changed)
    Q_PROPERTY(bool nightLight READ nightLight WRITE setNightLight NOTIFY changed)
    Q_PROPERTY(bool hasNightLight READ hasNightLight NOTIFY changed)

    Q_PROPERTY(QStringList firstPull READ firstPull NOTIFY layoutChanged)
    Q_PROPERTY(QStringList expandedOnly READ expandedOnly NOTIFY layoutChanged)
    Q_PROPERTY(QStringList available READ available NOTIFY layoutChanged)
    // Every tile the shell knows, in the order Available lists them.
    Q_PROPERTY(QStringList allTiles READ allTiles CONSTANT)
public:
    explicit QuickSettings(QObject *parent = nullptr);

    bool airplane() const { return m_airplane; }
    bool hasAirplane() const { return m_hasAirplane; }
    bool mobileData() const { return m_mobileData; }
    bool hasMobileData() const { return m_hasModem; }
    int signalLevel() const { return m_signalLevel; }
    QString network() const { return m_network; }
    bool noService() const { return m_noService; }
    bool powerSaver() const { return m_profile == "power-saver"; }
    bool hasPowerSaver() const { return m_hasProfiles; }
    bool nightLight() const;
    bool hasNightLight() const;

    void setAirplane(bool on);
    void setMobileData(bool on);
    void setPowerSaver(bool on);
    void setNightLight(bool on);

    QStringList firstPull() const { return m_firstPull; }
    QStringList expandedOnly() const { return m_expanded; }
    QStringList available() const;
    QStringList allTiles() const;

    // Saves a new layout (unknown or repeated ids are dropped).
    Q_INVOKABLE void setLayout(const QStringList &firstPull, const QStringList &expandedOnly);
    Q_INVOKABLE void resetLayout();
    // Reads the layout again when shell.conf changes under the shell
    // (Settings' Reset deletes the file).
    void loadLayout();

signals:
    void changed();
    void layoutChanged();

private slots:
    void rfkillChanged(const QString &iface, const QVariantMap &changed, const QStringList &invalidated);
    void nmChanged(const QString &iface, const QVariantMap &changed, const QStringList &invalidated);
    void profilesChanged(const QString &iface, const QVariantMap &changed, const QStringList &invalidated);
    void modemsChanged();

private:
    void readRfkill();
    void readNm();
    void readModems();
    void readProfiles();

    bool m_airplane = false;
    bool m_hasAirplane = false;
    bool m_mobileData = false;
    bool m_hasModem = false;
    int m_signalLevel = 0;
    QString m_network;
    bool m_noService = true;
    QString m_profile;
    bool m_hasProfiles = false;
    QString m_profilesService;
    GSetting *m_night = nullptr;

    QStringList m_firstPull;
    QStringList m_expanded;
};
