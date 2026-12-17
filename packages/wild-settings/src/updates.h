// Updates. Wild OS updates as one signed system image into the slot that is
// not running (docs/updates.md). wild-update (wildos-mobile-update) does
// the work as root and keeps its state in /run/wildos-update/status.json;
// this reads that file as it changes and asks for checks, downloads and the
// restart through the settings helper. Downloads run as a system service,
// so they carry on with Settings closed.
//
// Check now and Install go through the command-line tool
// /usr/bin/wild-update, as the user: "check --json" prints one JSON object
//   {"status": "up-to-date" | "available" | "error",
//    "updates": [{"version", "size", "notes": [..]}], "error": "text"}
// and "apply" installs what the last check found.
#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>

class Updates : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(bool supported READ supported NOTIFY changed)
    Q_PROPERTY(int available READ available NOTIFY changed)
    Q_PROPERTY(QString installedName READ installedName NOTIFY changed)
    Q_PROPERTY(QString installedVersion READ installedVersion NOTIFY changed)
    Q_PROPERTY(QString previousVersion READ previousVersion NOTIFY changed)
    Q_PROPERTY(QString updateVersion READ updateVersion NOTIFY changed)
    Q_PROPERTY(QString updateSize READ updateSize NOTIFY changed)
    Q_PROPERTY(QStringList notes READ notes NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY changed)
    Q_PROPERTY(QString lastChecked READ lastChecked NOTIFY changed)
    Q_PROPERTY(bool everChecked READ everChecked NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(QString result READ result NOTIFY changed)
    Q_PROPERTY(bool resultFailed READ resultFailed NOTIFY changed)
    Q_PROPERTY(bool night READ night WRITE setNight NOTIFY changed)
    // Download on mobile data: the overnight job may download on a metered
    // network.
    Q_PROPERTY(bool mobile READ mobile WRITE setMobile NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // /usr/bin/wild-update is on the phone; without it nothing can check.
    Q_PROPERTY(bool toolAvailable READ toolAvailable NOTIFY changed)
    // What the last Check now said: "", "up-to-date", "available" or
    // "error"; checkCount is how many updates it found.
    Q_PROPERTY(QString checkStatus READ checkStatus NOTIFY changed)
    Q_PROPERTY(int checkCount READ checkCount NOTIFY changed)
    Q_PROPERTY(bool installing READ installing NOTIFY changed)
public:
    explicit Updates(QObject *parent = nullptr);

    // idle, checking, available, downloading, ready (restart to update),
    // starting (the new system is on its first start)
    QString state() const { return m_state; }
    bool supported() const { return m_supported; }
    int available() const { return m_found > 0 ? m_found : (m_updateVersion.isEmpty() ? 0 : 1); }
    QString installedName() const { return m_installedName; }
    QString installedVersion() const { return m_installedVersion; }
    // The release in the other slot that the phone can go back to.
    QString previousVersion() const { return m_previousVersion; }
    QString updateVersion() const { return m_updateVersion; }
    QString updateSize() const;
    QStringList notes() const { return m_notes; }
    int progress() const { return m_progress; }
    QString lastChecked() const;
    bool everChecked() const { return m_checked > 0; }
    QString summary() const;
    QString result() const { return m_result; }
    bool resultFailed() const { return m_resultFailed; }
    bool night() const { return m_night; }
    void setNight(bool on);
    bool mobile() const { return m_mobile; }
    void setMobile(bool on);
    QString error() const
    {
        return !m_toolError.isEmpty() ? m_toolError : m_error.isEmpty() ? m_helperError : m_error;
    }
    bool toolAvailable() const;
    QString checkStatus() const { return m_checkStatus; }
    int checkCount() const { return m_found; }
    bool installing() const { return m_installing; }

    Q_INVOKABLE void check();
    Q_INVOKABLE void download();
    // wild-update apply: installs what Check now found.
    Q_INVOKABLE void install();
    Q_INVOKABLE void restart();
    Q_INVOKABLE void count() { reload(); }

signals:
    void changed();

private:
    void reload();
    void watch();
    void runHelper(const QStringList &args);
    void readCheck(const QByteArray &out, const QByteArray &err, int code);

    QFileSystemWatcher m_watcher;
    QTimer m_poll;
    bool m_supported = false;
    QString m_state = "idle";
    QString m_installedName;
    QString m_installedVersion;
    QString m_previousVersion;
    QString m_updateVersion;
    qint64 m_updateBytes = 0;
    QStringList m_notes;
    int m_progress = 0;
    qint64 m_checked = 0;
    QString m_result;
    bool m_resultFailed = false;
    bool m_night = false;
    bool m_mobile = false;
    QString m_error;
    QString m_helperError;
    QString m_checkStatus;
    QString m_toolError;
    int m_found = 0;
    bool m_checking = false;
    bool m_installing = false;
};
