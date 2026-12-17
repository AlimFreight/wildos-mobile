// The user's look and the app permission switches, kept in the two INI
// files the shell watches (docs/settings-keys.md):
//   ~/.config/wildos/style.conf   wallpaper, accent, home and lock looks
//   ~/.config/wildos/shell.conf   privacy/camera, privacy/microphone, privacy/location
// Settings writes; the shell follows within a second. Changes the shell
// makes (the quick controls' privacy chips) are picked up here too.
#pragma once

#include <QColor>
#include <QHash>
#include <QFileSystemWatcher>
#include <QObject>
#include <QSettings>
#include <QTimer>

class StyleConfig : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString wallpaper READ wallpaper WRITE setWallpaper NOTIFY changed)
    Q_PROPERTY(QString accent READ accent WRITE setAccent NOTIFY changed)
    Q_PROPERTY(QString appearance READ appearance WRITE setAppearance NOTIFY changed)
    Q_PROPERTY(QString homeLook READ homeLook WRITE setHomeLook NOTIFY changed)
    Q_PROPERTY(QString homeTint READ homeTint WRITE setHomeTint NOTIFY changed)
    Q_PROPERTY(QString homeShape READ homeShape WRITE setHomeShape NOTIFY changed)
    Q_PROPERTY(QString homeSize READ homeSize WRITE setHomeSize NOTIFY changed)
    Q_PROPERTY(int lockClockStyle READ lockClockStyle WRITE setLockClockStyle NOTIFY changed)
    Q_PROPERTY(QString lockClockColour READ lockClockColour WRITE setLockClockColour NOTIFY changed)
    Q_PROPERTY(QString lockNotifications READ lockNotifications WRITE setLockNotifications NOTIFY changed)
    Q_PROPERTY(bool lockShortcutTorch READ lockShortcutTorch WRITE setLockShortcutTorch NOTIFY changed)
    Q_PROPERTY(bool lockShortcutCamera READ lockShortcutCamera WRITE setLockShortcutCamera NOTIFY changed)
    Q_PROPERTY(qreal textScale READ textScale WRITE setTextScale NOTIFY changed)
    Q_PROPERTY(bool cameraAllowed READ cameraAllowed WRITE setCameraAllowed NOTIFY privacyChanged)
    Q_PROPERTY(bool microphoneAllowed READ microphoneAllowed WRITE setMicrophoneAllowed NOTIFY privacyChanged)
    Q_PROPERTY(bool locationAllowed READ locationAllowed WRITE setLocationAllowed NOTIFY privacyChanged)
public:
    explicit StyleConfig(QObject *parent = nullptr);

    static QString configDir();

    QString wallpaper() const { return str("wallpaper", "ember"); }
    // A hex colour; "wallpaper" from older builds reads as Glacier, the
    // default until a swatch is picked.
    QString accent() const
    {
        const QString v = str("accent", "#8fb4ff");
        return v.startsWith('#') ? v : QStringLiteral("#8fb4ff");
    }
    QString appearance() const { return str("appearance", "dark"); }
    QString homeLook() const
    {
        const QString v = str("home/look", "colour");
        return v == "tinted" || v == "dark" ? v : QStringLiteral("colour");
    }
    QString homeTint() const { return str("home/tint", "#ffab8f"); }
    QString homeShape() const { return str("home/shape", "rounded"); }
    QString homeSize() const { return str("home/size", "standard"); }
    int lockClockStyle() const { return m_style.value("lock/clockStyle", 0).toInt(); }
    QString lockClockColour() const { return str("lock/clockColour", "#ffffff"); }
    QString lockNotifications() const { return str("lock/notifications", "count"); }
    bool lockShortcutTorch() const { return m_style.value("lock/shortcutTorch", true).toBool(); }
    bool lockShortcutCamera() const { return m_style.value("lock/shortcutCamera", true).toBool(); }
    qreal textScale() const { return qBound(0.85, m_style.value("textScale", 1.0).toReal(), 1.3); }
    bool cameraAllowed() const { return m_shell.value("privacy/camera", true).toBool(); }
    bool microphoneAllowed() const { return m_shell.value("privacy/microphone", true).toBool(); }
    bool locationAllowed() const { return m_shell.value("privacy/location", false).toBool(); }

    // Slots, so QML can call them as well as assign the properties.
public slots:
    void setWallpaper(const QString &v) { put("wallpaper", v); }
    void setAccent(const QString &v) { put("accent", v); }
    void setAppearance(const QString &v) { put("appearance", v); }
    void setHomeLook(const QString &v) { put("home/look", v); }
    void setHomeTint(const QString &v) { put("home/tint", v); }
    void setHomeShape(const QString &v) { put("home/shape", v); }
    void setHomeSize(const QString &v) { put("home/size", v); }
    void setLockClockStyle(int v) { put("lock/clockStyle", qBound(0, v, 3)); }
    void setLockClockColour(const QString &v) { put("lock/clockColour", v); }
    void setLockNotifications(const QString &v) { put("lock/notifications", v); }
    void setLockShortcutTorch(bool v) { put("lock/shortcutTorch", v); }
    void setLockShortcutCamera(bool v) { put("lock/shortcutCamera", v); }
    void setTextScale(qreal v) { put("textScale", qBound(0.85, v, 1.3)); }
    void setCameraAllowed(bool v) { putShell("privacy/camera", v); }
    void setMicrophoneAllowed(bool v) { putShell("privacy/microphone", v); }
    void setLocationAllowed(bool v) { putShell("privacy/location", v); }

public:
    // Writes several style keys at once (the customise pages' Done), so the
    // shell sees one change rather than a run of them.
    Q_INVOKABLE void apply(const QVariantMap &values);

    // Photos the user could use as a wallpaper: pictures in their Pictures
    // folder, newest first.
    Q_INVOKABLE QStringList pictures() const;

    // Five swatches taken from a photo, most of the picture first, each
    // lifted to a light tone so the dark on-accent ink reads on it (the
    // built-in wallpapers' lists are in Wild.Ui's Wallpapers). Cached per
    // file, so the page can ask on every redraw.
    Q_INVOKABLE QStringList paletteFor(const QString &path) const;

    // The first-run flag (~/.config/wildos/welcome-done).
    Q_INVOKABLE bool welcomeDone() const;
    Q_INVOKABLE void setWelcomeDone();

signals:
    void changed();
    void privacyChanged();

private:
    QString str(const char *key, const char *fallback) const { return m_style.value(key, fallback).toString(); }
    void put(const QString &key, const QVariant &value);
    void putShell(const QString &key, const QVariant &value);
    void watch();

    QSettings m_style;
    QSettings m_shell;
    QFileSystemWatcher m_watcher;
    QTimer m_reread;
    mutable QHash<QString, QStringList> m_palettes;
};
