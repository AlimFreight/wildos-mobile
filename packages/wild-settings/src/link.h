// Settings > Computer: the paired Wild OS PC through the wildos-link
// daemon's D-Bus API (org.wildos.Link version 1 on the system bus; the
// interface XML is /usr/share/dbus-1/interfaces/org.wildos.Link.xml, and
// docs/phone-link.md). Settings only shows and changes what the daemon
// holds: the pairing, each feature's switch, and two actions, Lock
// computer and Send files. The keys never leave the daemon.
//
// WILDOS_LINK_BUS=session talks to a daemon on the session bus instead,
// for running Settings on a desktop.
#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class QDBusServiceWatcher;

class Link : public QObject
{
    Q_OBJECT
    // The daemon is installed (or running).
    Q_PROPERTY(bool available READ available NOTIFY changed)
    // The paired computer, as Devices() gives it: id, name, type,
    // reachable, presence, features (usable now), enabled (this phone's
    // switches), battery, charging, lastSeen. Empty when none.
    Q_PROPERTY(QVariantMap computer READ computer NOTIFY changed)
    Q_PROPERTY(bool paired READ paired NOTIFY changed)
    // Pairing: state (idle, open, code, waiting, paired, failed), and
    // name, code and why where the state has them.
    Q_PROPERTY(QVariantMap pairing READ pairing NOTIFY pairingChanged)
    // The value under Settings home's row and the Connected devices row.
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    // The feature modules the daemon has: a switch shows only for these.
    Q_PROPERTY(QStringList features READ features NOTIFY changed)
public:
    explicit Link(QObject *parent = nullptr);

    bool available() const { return m_available; }
    QVariantMap computer() const { return m_computer; }
    bool paired() const { return !m_computer.isEmpty(); }
    QVariantMap pairing() const { return m_pairing; }
    QString summary() const;
    QStringList features() const { return m_features; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void startPairing();
    Q_INVOKABLE void confirmPairing();
    Q_INVOKABLE void stopPairing();
    Q_INVOKABLE void unpair();
    Q_INVOKABLE bool featureOn(const QString &feature) const;
    Q_INVOKABLE void setFeature(const QString &feature, bool on);
    Q_INVOKABLE void lockComputer();
    // Sends each file with kdeconnect.share.request; message() says how
    // it went.
    Q_INVOKABLE void sendFiles(const QStringList &paths);
    // Send files' picker: a folder's visible entries, folders first, then
    // the newest files: { name, path, folder, size }.
    Q_INVOKABLE QVariantList listFiles(const QString &folder) const;

signals:
    void changed();
    void pairingChanged();
    // A short line for the page to show for a moment.
    void message(const QString &text);

private slots:
    void onDeviceChanged(const QString &id);
    void onPairingOpen(bool open);
    void onPairingCode(const QString &pairingId, const QString &code, const QString &peerName, const QString &peerType);
    void onPairingFinished(const QString &pairingId, const QString &id, const QString &reason);

private:
    QDBusConnection bus() const;
    void call(const QString &method, const QVariantList &args, const QString &failure);
    QString errorText(const QString &name, const QString &fallback) const;
    void setPairing(const QVariantMap &state);

    QDBusServiceWatcher *m_watcher = nullptr;
    bool m_available = false;
    QVariantMap m_computer;
    QVariantMap m_pairing;
    QString m_pairingId;
    QStringList m_features;
    QTimer m_pairingClock;
};
