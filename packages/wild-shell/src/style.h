// The look the user chose in Settings > Wallpaper and style, read from
// ~/.config/wildos/style.conf (docs/settings-keys.md). The Settings app
// writes the file; the shell follows changes within a second.
#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QPointF>
#include <QTimer>

class GSetting;

class Style : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString wallpaper READ wallpaper NOTIFY changed)
    Q_PROPERTY(QString wallpaperSource READ wallpaperSource NOTIFY changed)
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    // The accent as a colour: the hex the swatch wrote, or Glacier when
    // none was picked (and for the "wallpaper" of older builds).
    Q_PROPERTY(QColor accentColour READ accentColour NOTIFY changed)
    Q_PROPERTY(QString appearance READ appearance NOTIFY changed)
    // Dark theme now: appearance dark, or auto between sunset and sunrise.
    // Main.qml works the sun out and sets autoDark; the shell then writes
    // appearanceNow for the apps and GNOME's color-scheme for GTK.
    Q_PROPERTY(bool dark READ dark NOTIFY changed)
    Q_PROPERTY(bool autoDark READ autoDark WRITE setAutoDark NOTIFY changed)
    // Accessibility > Bold text (a11y/boldText).
    Q_PROPERTY(bool boldText READ boldText NOTIFY changed)
    // The interface font (font: albert or atkinson), chosen in setup.
    Q_PROPERTY(QString font READ font NOTIFY changed)
    Q_PROPERTY(QString homeLook READ homeLook NOTIFY changed)
    // Newly installed apps go on home by themselves (home/addNewApps).
    Q_PROPERTY(bool homeAddNewApps READ homeAddNewApps NOTIFY changed)
    Q_PROPERTY(QColor homeTint READ homeTint NOTIFY changed)
    Q_PROPERTY(QString homeShape READ homeShape NOTIFY changed)
    Q_PROPERTY(QString homeSize READ homeSize NOTIFY changed)
    Q_PROPERTY(int lockClockStyle READ lockClockStyle NOTIFY changed)
    Q_PROPERTY(QColor lockClockColour READ lockClockColour NOTIFY changed)
    Q_PROPERTY(QString lockNotifications READ lockNotifications NOTIFY changed)
    Q_PROPERTY(bool lockShortcutTorch READ lockShortcutTorch NOTIFY changed)
    Q_PROPERTY(bool lockShortcutCamera READ lockShortcutCamera NOTIFY changed)
    // L7: the PIN keys and dots do not light or move (onlookers cannot
    // follow the PIN); the haptic stays.
    Q_PROPERTY(bool lockHideKeyPresses READ lockHideKeyPresses NOTIFY changed)
    Q_PROPERTY(qreal textScale READ textScale NOTIFY changed)
    // Settings rows the shell honours (docs/settings-keys.md, style.conf).
    Q_PROPERTY(qreal displayScale READ displayScale NOTIFY changed)
    Q_PROPERTY(qreal motionScale READ motionScale NOTIFY changed)
    Q_PROPERTY(bool clock24 READ clock24 NOTIFY changed)
    Q_PROPERTY(bool batteryPercent READ batteryPercent NOTIFY changed)
    Q_PROPERTY(bool scramblePin READ scramblePin NOTIFY changed)
    Q_PROPERTY(bool lockMedia READ lockMedia NOTIFY changed)
    // Settings > Notifications > Sensitive notifications (lock/sensitive in
    // shell.conf): show one-time codes on the lock screen.
    Q_PROPERTY(bool lockSensitive READ lockSensitive NOTIFY changed)
    // Settings > System > Gestures > Navigation (gestures/navigation:
    // gestures or buttons).
    Q_PROPERTY(bool navButtons READ navButtons NOTIFY navButtonsChanged)
    // Settings > Lock screen > Show controls (lock/controls).
    Q_PROPERTY(bool lockControls READ lockControls NOTIFY changed)
    // Settings > Accessibility > Accessibility menu (a11y/menu).
    Q_PROPERTY(bool a11yMenu READ a11yMenu NOTIFY changed)
    // Settings > Accessibility > Magnification (a11y/magnifier, and
    // a11y/magnifierFollow for Follow typing).
    Q_PROPERTY(bool magnifier READ magnifier NOTIFY changed)
    Q_PROPERTY(bool magnifierFollow READ magnifierFollow NOTIFY changed)
    Q_PROPERTY(int backSensitivity READ backSensitivity NOTIFY changed)
    // Night Light and Extra dim (Settings > Display, Accessibility).
    Q_PROPERTY(bool nightLight READ nightLight NOTIFY changed)
    // Whether the schedule has Night Light on now (the shell's clock sets
    // it), and whether it is on at all: by hand, or by the schedule unless
    // the tile turned it off for the rest of that stretch.
    Q_PROPERTY(bool nightScheduled READ nightScheduled WRITE setNightScheduled NOTIFY changed)
    Q_PROPERTY(bool nightOn READ nightOn NOTIFY changed)
    Q_PROPERTY(int nightIntensity READ nightIntensity NOTIFY changed)
    Q_PROPERTY(QString nightSchedule READ nightSchedule NOTIFY changed)
    Q_PROPERTY(bool extraDim READ extraDim NOTIFY changed)
    // Display > Colours: natural, boosted or adaptive.
    Q_PROPERTY(QString colourMode READ colourMode NOTIFY changed)
    // Night Light's Custom time, minutes after midnight.
    Q_PROPERTY(int nightFrom READ nightFrom NOTIFY changed)
    Q_PROPERTY(int nightTo READ nightTo NOTIFY changed)
    Q_PROPERTY(bool invertColours READ invertColours NOTIFY changed)
    // Colour correction (a11y/colourCorrection, a11y/colourCorrectionMode):
    // deuteranomaly, protanomaly, tritanomaly or greyscale.
    Q_PROPERTY(QString colourCorrection READ colourCorrection NOTIFY changed)
    // Lockdown in the power menu.
    Q_PROPERTY(bool lockdownInMenu READ lockdownInMenu NOTIFY changed)
    // Accessibility: how long a touch is held before it counts as a long
    // press, and how long a notification banner stays.
    Q_PROPERTY(qreal holdSeconds READ holdSeconds NOTIFY changed)
    Q_PROPERTY(int bannerSeconds READ bannerSeconds NOTIFY changed)
    // Settings > Sound > Media: the player stays in the pull-down when
    // paused or stopped.
    Q_PROPERTY(bool pinMedia READ pinMedia NOTIFY changed)
    // Settings > Notifications: a dot on the icon of an app with
    // notifications, and Snooze behind a notification swiped aside.
    Q_PROPERTY(bool notificationDots READ notificationDots NOTIFY changed)
    // Settings > Notifications > Bubbles (notifications/bubbles).
    Q_PROPERTY(bool bubbles READ bubbles NOTIFY changed)
    Q_PROPERTY(bool allowSnooze READ allowSnooze NOTIFY changed)
    // Latitude and longitude of the time zone's city (zone1970.tab), for
    // sunset and sunrise without asking for location; NaN if unknown.
    Q_PROPERTY(QPointF zoneLocation READ zoneLocation NOTIFY changed)
    // Board data (weather, favourites, a timer) for comparing the shell with
    // the design. Off unless WILD_SHELL_PREVIEW=1 or ~/.config/wildos/shell-preview exists.
    Q_PROPERTY(bool preview READ preview NOTIFY changed)
public:
    explicit Style(QObject *parent = nullptr);

    QString wallpaper() const { return m_wallpaper; }
    QString wallpaperSource() const;
    QString accent() const { return m_accent; }
    QColor accentColour() const;
    QString appearance() const { return m_appearance; }
    bool dark() const;
    bool autoDark() const { return m_autoDark; }
    void setAutoDark(bool on);
    bool boldText() const { return m_boldText; }
    QString font() const { return m_font; }
    QString homeLook() const { return m_homeLook; }
    bool homeAddNewApps() const { return m_homeAddNewApps; }
    QColor homeTint() const { return m_homeTint; }
    QString homeShape() const { return m_homeShape; }
    QString homeSize() const { return m_homeSize; }
    int lockClockStyle() const { return m_lockClockStyle; }
    QColor lockClockColour() const { return m_lockClockColour; }
    QString lockNotifications() const { return m_lockNotifications; }
    bool lockShortcutTorch() const { return m_torch; }
    bool lockHideKeyPresses() const { return m_hideKeys; }
    bool lockShortcutCamera() const { return m_camera; }
    qreal textScale() const { return m_textScale; }
    qreal displayScale() const { return m_displayScale; }
    qreal motionScale() const { return m_motionScale; }
    bool clock24() const { return m_clock24; }
    bool batteryPercent() const { return m_batteryPercent; }
    bool scramblePin() const { return m_scramblePin; }
    bool lockMedia() const { return m_lockMedia; }
    int backSensitivity() const { return m_backSensitivity; }
    bool nightLight() const { return m_nightLight; }
    int nightIntensity() const { return m_nightIntensity; }
    QString nightSchedule() const { return m_nightSchedule; }
    bool extraDim() const { return m_extraDim; }
    QString colourMode() const { return m_colourMode; }
    int nightFrom() const { return m_nightFrom; }
    int nightTo() const { return m_nightTo; }
    bool invertColours() const { return m_invertColours; }
    QString colourCorrection() const { return m_colourCorrection; }
    bool lockSensitive() const { return m_lockSensitive; }
    bool navButtons() const { return m_navButtons; }
    bool lockControls() const { return m_lockControls; }
    bool a11yMenu() const { return m_a11yMenu; }
    bool magnifier() const { return m_magnifier; }
    bool magnifierFollow() const { return m_magnifierFollow; }
    // The Night Light tile writes the same key Settings does.
    Q_INVOKABLE void setNightLight(bool on);
    bool nightScheduled() const { return m_nightScheduled; }
    void setNightScheduled(bool on);
    bool nightOn() const { return m_nightLight || (m_nightScheduled && !m_nightHeldOff); }
    // The tile: off overrides the schedule until its stretch ends, on
    // lifts that override or else turns it on by hand.
    Q_INVOKABLE void toggleNight();
    bool lockdownInMenu() const { return m_lockdownInMenu; }
    qreal holdSeconds() const { return m_holdSeconds; }
    int bannerSeconds() const { return m_bannerSeconds; }
    bool pinMedia() const { return m_pinMedia; }
    bool notificationDots() const { return m_notificationDots; }
    bool bubbles() const { return m_bubbles; }
    bool allowSnooze() const { return m_allowSnooze; }
    QPointF zoneLocation() const { return m_zoneLocation; }
    bool preview() const { return m_preview; }

    static QString configDir();

signals:
    void navButtonsChanged();
    void changed();

private:
    static QPointF zoneLocation(const QString &zone);
    void load();
    void watch();
    void followAppearance();

    QString m_path;
    QFileSystemWatcher m_watcher;
    QTimer m_reload;

    QString m_wallpaper = "ember";
    QString m_accent = "#8fb4ff";
    QString m_appearance = "dark";
    QString m_appearanceNow;
    bool m_autoDark = true;
    // Until Main.qml has worked the sun out once, auto is not written.
    bool m_autoKnown = false;
    bool m_boldText = false;
    QString m_font = QStringLiteral("Albert Sans");
    GSetting *m_colorScheme = nullptr;
    QString m_homeLook = "colour";
    bool m_homeAddNewApps = true;
    QColor m_homeTint = QColor("#ffab8f");
    QString m_homeShape = "rounded";
    QString m_homeSize = "standard";
    int m_lockClockStyle = 0;
    QColor m_lockClockColour = QColor("#ffffff");
    QString m_lockNotifications = "count";
    bool m_torch = true;
    bool m_hideKeys = false;
    bool m_camera = true;
    qreal m_textScale = 1.0;
    qreal m_displayScale = 1.0;
    qreal m_motionScale = 1.0;
    bool m_clock24 = true;
    bool m_batteryPercent = true;
    bool m_scramblePin = false;
    bool m_lockMedia = true;
    int m_backSensitivity = 50;
    bool m_nightLight = false;
    bool m_nightScheduled = false;
    bool m_nightHeldOff = false;
    int m_nightIntensity = 50;
    QString m_nightSchedule = QStringLiteral("sun");
    bool m_extraDim = false;
    QString m_colourMode = QStringLiteral("adaptive");
    int m_nightFrom = 22 * 60;
    int m_nightTo = 7 * 60;
    bool m_invertColours = false;
    QString m_colourCorrection;
    bool m_lockSensitive = false;
    bool m_navButtons = false;
    bool m_lockControls = true;
    bool m_a11yMenu = false;
    bool m_magnifier = false;
    bool m_magnifierFollow = true;
    bool m_lockdownInMenu = true;
    qreal m_holdSeconds = 0.38;
    int m_bannerSeconds = 5;
    bool m_pinMedia = true;
    bool m_notificationDots = true;
    bool m_bubbles = false;
    bool m_allowSnooze = true;
    QPointF m_zoneLocation = QPointF(qQNaN(), qQNaN());
    bool m_preview = false;
};
