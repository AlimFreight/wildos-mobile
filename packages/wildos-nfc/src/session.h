// Whether a tag may be read now: the phone unlocked (the shell's
// org.gnome.ScreenSaver), its screen on (the shell's perf-state file, the
// one wildos-perfd reads) and the NFC switch in Settings on (rfkill).
#pragma once

#include <QHash>
#include <QObject>
#include <QSocketNotifier>

class QFileSystemWatcher;

class Session : public QObject
{
    Q_OBJECT
public:
    explicit Session(QObject *parent = nullptr);
    ~Session() override;

    bool unlocked() const { return m_unlocked; }
    bool screenOn() const { return m_screenOn; }
    bool nfcAllowed() const { return m_nfcAllowed; }
    // Unlocked, screen on and the switch on.
    bool ready() const { return m_unlocked && m_screenOn && m_nfcAllowed; }

signals:
    void changed();

private slots:
    void onLockChanged(bool locked);
    void queryLock();
    void readScreen();
    void readRfkill();

private:
    void openRfkill();
    void rescanRfkill();
    void update(bool unlocked, bool screenOn, bool nfcAllowed);

    bool m_unlocked = false;
    bool m_screenOn = true;
    bool m_nfcAllowed = true;
    QString m_stateDir;
    QFileSystemWatcher *m_watcher = nullptr;
    int m_rfkillFd = -1;
    QSocketNotifier *m_rfkillNotifier = nullptr;
    // rfkill index -> blocked, for NFC switches only.
    QHash<quint32, bool> m_nfcBlocked;
};
