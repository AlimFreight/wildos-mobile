// Small system access for the pages that talk to command-line tools and
// files the user owns (gsettings, timedatectl, mmcli, nmcli, restic, du,
// journalctl, udisksctl), and IniFile for the shared settings files in
// docs/settings-keys.md. Everything runs as the user; root still goes
// through the helper (D36).
#pragma once

#include <QFileSystemWatcher>
#include <QJSValue>
#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QVariantMap>

#include <memory>

class Sys : public QObject
{
    Q_OBJECT
public:
    explicit Sys(QObject *parent = nullptr);

    // Runs a program and waits for it: { code, out, err }. For quick tools
    // only (gsettings, timedatectl show); anything slow uses start().
    Q_INVOKABLE QVariantMap run(const QString &program, const QStringList &args, int timeoutMs = 4000);
    // Runs a program in the background and calls back with { code, out, err }.
    // env adds variables (restic's password goes this way, never on the
    // command line); input is written to its standard input.
    Q_INVOKABLE void start(const QString &program, const QStringList &args, const QJSValue &callback,
                           const QVariantMap &env = {}, const QString &input = {});
    Q_INVOKABLE bool has(const QString &program) const;

    Q_INVOKABLE QString home() const;
    Q_INVOKABLE QString configDir() const;
    Q_INVOKABLE QString dataDir() const;
    Q_INVOKABLE QString runtimeDir() const;
    Q_INVOKABLE bool exists(const QString &path) const;
    // When a file or folder was last changed, in ms since 1970; 0 if absent.
    Q_INVOKABLE double fileTime(const QString &path) const;
    Q_INVOKABLE QString readFile(const QString &path) const;
    // Writes a file the user owns, making its folder; private files get 0600.
    Q_INVOKABLE bool writeFile(const QString &path, const QString &text, bool priv = false);
    Q_INVOKABLE bool removeFile(const QString &path);
    Q_INVOKABLE QStringList listDir(const QString &path, const QString &filter = {}) const;
    // Empties a folder inside the home folder (caches, trash). Refuses
    // anything outside it, the home folder itself and the settings.
    Q_INVOKABLE bool emptyDir(const QString &path);

    // Disk space of the filesystem holding path: { total, free }.
    Q_INVOKABLE QVariantMap disk(const QString &path) const;
    // Sizes as people read them: 1.2 GB, 340 MB.
    Q_INVOKABLE QString size(double bytes) const;

    // The shell's capabilities file ($XDG_RUNTIME_DIR/wildos/shell-capabilities),
    // key=value lines saying what the running shell supports.
    Q_INVOKABLE bool shellCan(const QString &key) const;

    // A setting in GSettings, as text (gsettings get), and setting one.
    Q_INVOKABLE QString gsetting(const QString &schema, const QString &key) const;
    Q_INVOKABLE bool setGsetting(const QString &schema, const QString &key, const QString &value);

    Q_INVOKABLE QString osRelease(const QString &key) const;

    // Rows of a read-only SQLite query, as maps of column to value. For
    // reading other apps' documented tables (Messages' threads).
    Q_INVOKABLE QVariantList sqlite(const QString &path, const QString &sql) const;
};

// One INI file in ~/.config/wildos (QSettings format), for QML:
//   IniFile { id: conf; name: "emergency" }
//   conf.value("medical/blood", "")  conf.setValue("medical/blood", "O+")
// revision changes whenever the file does, so bindings can depend on it.
class IniFile : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(int revision READ revision NOTIFY changed)
public:
    explicit IniFile(QObject *parent = nullptr);

    QString name() const { return m_name; }
    void setName(const QString &name);
    int revision() const { return m_revision; }

    Q_INVOKABLE QVariant value(const QString &key, const QVariant &fallback = {}) const;
    Q_INVOKABLE bool boolValue(const QString &key, bool fallback) const;
    Q_INVOKABLE QStringList listValue(const QString &key, const QStringList &fallback = {}) const;
    Q_INVOKABLE void setValue(const QString &key, const QVariant &value);
    Q_INVOKABLE void remove(const QString &key);
    Q_INVOKABLE QStringList childKeys(const QString &group) const;
    Q_INVOKABLE QString path() const;

signals:
    void nameChanged();
    void changed();

private:
    void watch();

    QString m_name;
    std::unique_ptr<QSettings> m_settings;
    QFileSystemWatcher m_watcher;
    QTimer m_reread;
    int m_revision = 0;
};
