#include "style.h"

#include <QDBusVariant>

#include <QDBusMessage>

#include <QDBusConnection>
#include "gsetting.h"

#include <QRegularExpression>

#include <QFile>

#include <cstdio>

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

// The first of each list is the default (Icons board: dark, rounded).
// The first is the default: the Wild set (build brief).
static const QStringList kLooks = {"colour", "dark", "tinted"};
static const QStringList kShapes = {"rounded", "circle", "squircle", "natural"};
// What Settings writes for lock/notifications: "none" is Don't show, and
// "hide-silent" shows everything but low urgency notifications.
static const QStringList kNotifications = {"count", "hide-details", "show-all", "hide-silent", "none"};
static const QString kWallpaperDir = "/usr/share/backgrounds/wildos/";

QString Style::configDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/wildos";
}

Style::Style(QObject *parent)
    : QObject(parent)
    , m_path(configDir() + "/style.conf")
{
    // The Settings app saves through QSettings, which writes a new file and
    // renames it over the old one: the file watch is lost on every save, so
    // the directory is watched too and the file watch put back.
    m_reload.setSingleShot(true);
    m_reload.setInterval(150);
    connect(&m_reload, &QTimer::timeout, this, [this] {
        watch();
        load();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reload, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reload, qOverload<>(&QTimer::start));
    m_colorScheme = new GSetting("org.gnome.desktop.interface", "color-scheme", this);
    watch();
    load();
}

bool Style::dark() const
{
    if (m_appearance == QLatin1String("light")) {
        return false;
    }
    return m_appearance == QLatin1String("auto") ? m_autoDark : true;
}

void Style::setAutoDark(bool on)
{
    if (on == m_autoDark && m_autoKnown) {
        return;
    }
    m_autoDark = on;
    m_autoKnown = true;
    followAppearance();
    emit changed();
}

// Apps cannot see the sun, so auto's answer goes in the file they already
// watch; written only when it changes, twice a day at most. GTK and
// libadwaita apps take GNOME's color-scheme.
void Style::followAppearance()
{
    if (m_appearance == QLatin1String("auto")) {
        if (!m_autoKnown) {
            return;
        }
        const QString now = m_autoDark ? QStringLiteral("dark") : QStringLiteral("light");
        if (now != m_appearanceNow) {
            QSettings s(m_path, QSettings::IniFormat);
            s.setValue("appearanceNow", now);
            s.sync();
            m_appearanceNow = now;
        }
    }
    const QString scheme = dark() ? QStringLiteral("prefer-dark") : QStringLiteral("default");
    if (m_colorScheme && m_colorScheme->valid() && m_colorScheme->value().toString() != scheme) {
        m_colorScheme->set(scheme);
    }
}

void Style::watch()
{
    const QString dir = configDir();
    if (!QFileInfo::exists(dir)) {
        QDir().mkpath(dir);
    }
    if (!m_watcher.directories().contains(dir)) {
        m_watcher.addPath(dir);
    }
    if (QFileInfo::exists(m_path) && !m_watcher.files().contains(m_path)) {
        m_watcher.addPath(m_path);
    }
}

static QColor colourOr(const QVariant &v, const QColor &fallback)
{
    const QColor c(v.toString());
    return c.isValid() ? c : fallback;
}

static QString oneOf(const QVariant &v, const QStringList &allowed)
{
    const QString s = v.toString();
    return allowed.contains(s) ? s : allowed.first();
}

// ISO 6709 as zone1970.tab writes it: +DDMM[SS] then +DDDMM[SS].
static double sexagesimal(const QString &s, int degreeDigits)
{
    const double sign = s.startsWith('-') ? -1 : 1;
    const QString d = s.mid(1);
    const double deg = d.left(degreeDigits).toDouble();
    const double min = d.mid(degreeDigits, 2).toDouble();
    const double sec = d.size() > degreeDigits + 2 ? d.mid(degreeDigits + 2, 2).toDouble() : 0;
    return sign * (deg + min / 60 + sec / 3600);
}

QPointF Style::zoneLocation(const QString &zone)
{
    QFile tab("/usr/share/zoneinfo/zone1970.tab");
    if (zone.isEmpty() || !tab.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QPointF(qQNaN(), qQNaN());
    }
    while (!tab.atEnd()) {
        const QStringList f = QString::fromUtf8(tab.readLine()).trimmed().split('\t');
        if (f.size() < 3 || f.at(2) != zone) {
            continue;
        }
        const QString c = f.at(1);
        const int split = c.indexOf(QRegularExpression("[+-]"), 1);
        if (split < 0) {
            break;
        }
        return QPointF(sexagesimal(c.left(split), 2), sexagesimal(c.mid(split), 3));
    }
    return QPointF(qQNaN(), qQNaN());
}

void Style::setNightLight(bool on)
{
    QSettings s(m_path, QSettings::IniFormat);
    s.setValue("display/nightLight", on);
    s.sync();
    load();
}

void Style::setNightScheduled(bool on)
{
    if (on == m_nightScheduled) {
        return;
    }
    m_nightScheduled = on;
    if (!on) {
        m_nightHeldOff = false;
    }
    emit changed();
}

void Style::toggleNight()
{
    if (nightOn()) {
        if (m_nightScheduled && !m_nightHeldOff) {
            m_nightHeldOff = true;
            emit changed();
        }
        if (m_nightLight) {
            setNightLight(false);
        }
    } else if (m_nightScheduled && m_nightHeldOff) {
        m_nightHeldOff = false;
        emit changed();
    } else {
        setNightLight(true);
    }
}

// Sandboxed apps cannot see ~/.config/wildos (it also holds emergency
// contacts and the like), so they get a copy of style.conf alone, in a
// folder wild-apps mounts read-only as their ~/.config/wildos. Written by
// rename, like QSettings does, so their folder watch sees each change.
static void shareWithApps(const QString &path)
{
    const QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR") + QStringLiteral("/wildos-style");
    if (dir.startsWith(QLatin1Char('/')) && QDir().mkpath(dir)) {
        const QString tmp = dir + QStringLiteral("/.style.conf.new");
        QFile::remove(tmp);
        if (QFile::copy(path, tmp)) {
            QFile::setPermissions(tmp, QFile::ReadOwner | QFile::WriteOwner);
            if (::rename(QFile::encodeName(tmp).constData(), QFile::encodeName(dir + QStringLiteral("/style.conf")).constData()) != 0) {
                QFile::remove(tmp);
            }
        }
    }
}

void Style::load()
{
    shareWithApps(m_path);
    QSettings s(m_path, QSettings::IniFormat);
    m_wallpaper = s.value("wallpaper", "ember").toString();
    m_accent = s.value("accent", "#8fb4ff").toString();
    m_appearance = oneOf(s.value("appearance"), {QStringLiteral("dark"), QStringLiteral("light"), QStringLiteral("auto")});
    m_appearanceNow = s.value("appearanceNow").toString();
    m_boldText = s.value("a11y/boldText", false).toBool();
    m_homeLook = oneOf(s.value("home/look"), kLooks);
    m_homeAddNewApps = s.value("home/addNewApps", true).toBool();
    m_homeTint = colourOr(s.value("home/tint"), QColor("#ffab8f"));
    m_homeShape = oneOf(s.value("home/shape"), kShapes);
    // "standard" is the 4 x 4 grid, "dense" 5 x 5; "large" from older
    // builds reads as 4 x 4.
    m_homeSize = s.value("home/size").toString() == "dense" ? "dense" : "standard";
    m_lockClockStyle = qBound(0, s.value("lock/clockStyle", 0).toInt(), 3);
    m_lockClockColour = colourOr(s.value("lock/clockColour"), QColor("#ffffff"));
    m_lockNotifications = oneOf(s.value("lock/notifications"), kNotifications);
    m_torch = s.value("lock/shortcutTorch", true).toBool();
    m_camera = s.value("lock/shortcutCamera", true).toBool();
    m_hideKeys = s.value("lock/hideKeyPresses", false).toBool();
    m_textScale = qBound(0.85, s.value("textScale", 1.0).toReal(), 1.3);
    m_font = s.value("font", "albert").toString() == "atkinson" ? QStringLiteral("Atkinson Hyperlegible") : QStringLiteral("Albert Sans");
    m_displayScale = qBound(0.85, s.value("displayScale", 1.0).toReal(), 1.2);
    m_motionScale = qBound(0.0, s.value("motionScale", 1.0).toReal(), 2.0);
    m_clock24 = s.value("clock/24h", true).toBool();
    m_batteryPercent = s.value("status/batteryPercent", true).toBool();
    m_scramblePin = s.value("lock/scramble", false).toBool();
    m_lockMedia = s.value("lock/media", true).toBool();
    m_lockSensitive = s.value("lock/sensitive", false).toBool();
    m_lockControls = s.value("lock/controls", true).toBool();
    m_a11yMenu = s.value("a11y/menu", false).toBool();
    m_magnifier = s.value("a11y/magnifier", false).toBool();
    m_magnifierFollow = s.value("a11y/magnifierFollow", true).toBool();
    // Developer options the compositor draws (wild-overlays.c): set over
    // its debug interface whenever they change, and at every start.
    {
        const QList<QPair<const char *, const char *>> debug = {
            {"dev/showTaps", "TouchPoints"}, {"dev/pointerLocation", "PointerLocation"}, {"dev/frameRate", "FrameRate"}};
        const bool devOn = s.value("dev/on", false).toBool();
        for (const auto &d : debug) {
            QDBusMessage m = QDBusMessage::createMethodCall("mobi.phosh.Phoc.DebugControl", "/mobi/phosh/Phoc/DebugControl",
                                                            "org.freedesktop.DBus.Properties", "Set");
            m << QStringLiteral("mobi.phosh.Phoc.DebugControl") << QString::fromLatin1(d.second)
              << QVariant::fromValue(QDBusVariant(devOn && s.value(d.first, false).toBool()));
            QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
        }
    }
    const bool buttons = s.value("gestures/navigation", "gestures").toString() == u"buttons";
    if (buttons != m_navButtons) {
        m_navButtons = buttons;
        emit navButtonsChanged();
    }
    m_backSensitivity = qBound(0, s.value("gestures/backSensitivity", 50).toInt(), 100);
    m_nightLight = s.value("display/nightLight", false).toBool();
    m_nightIntensity = qBound(0, s.value("display/nightIntensity", 50).toInt(), 100);
    m_nightSchedule = oneOf(s.value("display/nightSchedule"), {QStringLiteral("sun"), QStringLiteral("none"), QStringLiteral("custom")});
    m_extraDim = s.value("a11y/extraDim", false).toBool();
    m_colourMode = oneOf(s.value("display/colours"), {QStringLiteral("adaptive"), QStringLiteral("natural"), QStringLiteral("boosted")});
    auto minutes = [](const QVariant &v, int fallback) {
        const QStringList hm = v.toString().split(':');
        return hm.size() == 2 ? qBound(0, hm[0].toInt() * 60 + hm[1].toInt(), 24 * 60 - 1) : fallback;
    };
    m_nightFrom = minutes(s.value("display/nightFrom"), 22 * 60);
    m_nightTo = minutes(s.value("display/nightTo"), 7 * 60);
    m_invertColours = s.value("a11y/invertColours", false).toBool();
    m_colourCorrection = s.value("a11y/colourCorrection", false).toBool()
        ? s.value("a11y/colourCorrectionMode", "deuteranomaly").toString() : QString();
    m_lockdownInMenu = s.value("lock/lockdownInMenu", true).toBool();
    m_holdSeconds = qBound(0.25, s.value("a11y/holdSeconds", 0.38).toReal(), 2.0);
    m_bannerSeconds = qBound(3, s.value("a11y/bannerSeconds", 5).toInt(), 120);
    m_pinMedia = s.value("media/pin", true).toBool();
    m_notificationDots = s.value("notifications/dots", true).toBool();
    m_bubbles = s.value("notifications/bubbles", false).toBool();
    m_allowSnooze = s.value("notifications/snooze", true).toBool();
    m_zoneLocation = zoneLocation(QFileInfo("/etc/localtime").symLinkTarget().section("zoneinfo/", 1));
    m_preview = qEnvironmentVariable("WILD_SHELL_PREVIEW") == "1"
        || QFileInfo::exists(configDir() + "/shell-preview");
    followAppearance();
    emit changed();
}

QColor Style::accentColour() const
{
    const QColor glacier("#8fb4ff");
    return m_accent.startsWith('#') ? colourOr(m_accent, glacier) : glacier;
}

QString Style::wallpaperSource() const
{
    if (m_wallpaper.startsWith('/') && QFileInfo::exists(m_wallpaper)) {
        return QUrl::fromLocalFile(m_wallpaper).toString();
    }
    for (const QString &ext : {".jpg", ".png", ".webp"}) {
        const QString path = kWallpaperDir + m_wallpaper + ext;
        if (QFileInfo::exists(path)) {
            return QUrl::fromLocalFile(path).toString();
        }
    }
    return QUrl::fromLocalFile(kWallpaperDir + "ember.jpg").toString();
}
