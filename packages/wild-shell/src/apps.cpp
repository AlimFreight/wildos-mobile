#include "apps.h"

#include "appscope.h"
#include "dbusasync.h"

#include <QCollator>
#include <algorithm>
#include <QDir>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

// Upstream apps that have a Wild OS pebble icon. Keys match assets/icons/.
static const QHash<QString, QString> kIconKeys = {
    {"org.gnome.Calls", "phone"},
    {"sm.puri.Chatty", "messages"},
    {"org.gnome.Chatty", "messages"},
    {"me.gapixels.Megapixels", "camera"},
    {"org.postmarketos.Megapixels", "camera"},
    {"org.gnome.Snapshot", "camera"},
    {"org.gnome.Loupe", "photos"},
    {"firefox-esr", "browser"},
    {"org.gnome.Epiphany", "browser"},
    {"org.gnome.Geary", "mail"},
    {"org.gnome.Lollypop", "music"},
    {"org.gnome.Maps", "maps"},
    {"org.gnome.Calendar", "calendar"},
    {"org.gnome.Contacts", "contacts"},
    {"org.gnome.Software", "store"},
    {"org.gnome.Settings", "settings"},
    {"gnome-control-center", "settings"},
    {"org.wildos.Settings", "settings"},
    {"org.gnome.Calculator", "calculator"},
    {"org.gnome.clocks", "clock"},
    {"de.schmidhuberj.Portfolio", "files"},
    {"dev.tchx84.Portfolio", "files"},
    {"org.gnome.Nautilus", "files"},
    {"org.gnome.TextEditor", "notes"},
    {"org.gnome.SoundRecorder", "voice"},
    {"org.wildos.Phone", "phone"},
    {"org.wildos.Messages", "messages"},
    {"org.wildos.Camera", "camera"},
    {"org.wildos.Photos", "photos"},
    {"org.wildos.Store", "store"},
    // Wild OS platform apps from the Store (D49).
    {"org.wildos.Calculator", "calculator"},
    {"org.wildos.Clock", "clock"},
    {"org.wildos.Notes", "notes"},
    {"org.wildos.Files", "files"},
    {"org.wildos.Contacts", "contacts"},
    {"org.wildos.Calendar", "calendar"},
    {"org.wildos.Browser", "browser"},
    {"org.wildos.Mail", "mail"},
    {"org.wildos.Music", "music"},
    {"org.wildos.Maps", "maps"},
};

// Wild OS apps that take the place of upstream ones. Home, the dock and the
// lock screen name the upstream ids; when ours is installed they get ours.
static const QHash<QString, QString> kReplacedBy = {
    {"org.gnome.Calls", "org.wildos.Phone"},
    {"sm.puri.Chatty", "org.wildos.Messages"},
    {"org.gnome.Chatty", "org.wildos.Messages"},
    {"org.gnome.Snapshot", "org.wildos.Camera"},
    {"me.gapixels.Megapixels", "org.wildos.Camera"},
    {"org.postmarketos.Megapixels", "org.wildos.Camera"},
    {"org.gnome.Loupe", "org.wildos.Photos"},
    {"org.gnome.Software", "org.wildos.Store"},
    {"org.gnome.Settings", "org.wildos.Settings"},
    {"gnome-control-center", "org.wildos.Settings"},
};

// Desktop names the shell answers to in OnlyShowIn / NotShowIn.
static const QStringList kDesktops = {"Wild", "Phosh", "GNOME"};

// Waydroid writes a launcher for every Android app, the stock LineageOS
// ones included, and one for its own full-screen Android. All apps shows
// only the Android apps the person installed (docs/android-apps.md).
static bool isAndroidSystemEntry(const QString &id)
{
    static const QRegularExpression stock(
        QStringLiteral("^waydroid\\.(com\\.android\\.|org\\.lineageos\\.|com\\.google\\.android\\.)"));
    return id.compare(QLatin1String("Waydroid"), Qt::CaseInsensitive) == 0 || stock.match(id).hasMatch();
}

static bool isAndroidApp(const QString &id)
{
    return id.startsWith(QLatin1String("waydroid."));
}

AppModel::AppModel(QObject *parent)
    : QAbstractListModel(parent)
{
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(500);
    connect(&m_reloadTimer, &QTimer::timeout, this, &AppModel::reload);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reloadTimer,
            qOverload<>(&QTimer::start));
    reload();
}

// Reads one group of a desktop file, [Desktop Entry] by default. QSettings
// is no use here: it treats commas in values as list separators.
static QHash<QString, QString> readDesktopEntry(const QString &path,
                                                const QString &group = "Desktop Entry")
{
    QHash<QString, QString> entry;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return entry;
    }
    const QString header = "[" + group + "]";
    bool inEntry = false;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith('[')) {
            inEntry = line == header;
            continue;
        }
        if (!inEntry || line.isEmpty() || line.startsWith('#')) {
            continue;
        }
        const int eq = line.indexOf('=');
        if (eq > 0) {
            entry.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
        }
    }
    return entry;
}

static QString localized(const QHash<QString, QString> &e, const QString &key)
{
    const QString lang = QLocale().name();
    for (const QString &k : {key + "[" + lang + "]", key + "[" + lang.section('_', 0, 0) + "]", key}) {
        const QString v = e.value(k);
        if (!v.isEmpty()) {
            return v;
        }
    }
    return {};
}

void AppModel::reload()
{
    ++m_iconGeneration;
    // The Store writes an app's icon into the user's hicolor folders, maybe
    // after its desktop file; a change there reloads too.
    const QString icons = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + "/icons/hicolor";
    for (const QString &size : QDir(icons).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString apps = icons + "/" + size + "/apps";
        if (QFileInfo::exists(apps) && !m_watcher.directories().contains(apps)) {
            m_watcher.addPath(apps);
        }
    }
    QHash<QString, App> byId;
    QSet<QString> darkHidden;
    // Platform apps install into ~/.local/share/applications. A Flatpak
    // someone sideloads puts its exports on XDG_DATA_DIRS itself (its
    // systemd environment generator), so its apps show up here too.
    const QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    // Earlier directories (the user's own) win over system ones.
    for (auto it = dirs.crbegin(); it != dirs.crend(); ++it) {
        QDir dir(*it);
        if (!dir.exists()) {
            // On a fresh phone the first install creates the folder; watch
            // the nearest folder that exists so the new one is noticed.
            QString parent = QFileInfo(dir.absolutePath()).absolutePath();
            while (!parent.isEmpty() && parent != "/" && !QFileInfo::exists(parent)) {
                parent = QFileInfo(parent).absolutePath();
            }
            if (!parent.isEmpty() && parent != "/" && !m_watcher.directories().contains(parent)) {
                m_watcher.addPath(parent);
            }
            continue;
        }
        if (!m_watcher.directories().contains(dir.absolutePath())) {
            m_watcher.addPath(dir.absolutePath());
        }
        for (const QFileInfo &fi : dir.entryInfoList({"*.desktop"}, QDir::Files)) {
            const auto s = readDesktopEntry(fi.absoluteFilePath());
            const QString id = fi.completeBaseName();
            const bool hidden = s.value("NoDisplay") == "true"
                || s.value("Hidden") == "true"
                || isAndroidSystemEntry(id)
                || s.value("Type") != "Application";
            const QStringList only = s.value("OnlyShowIn").split(';', Qt::SkipEmptyParts);
            const QStringList not_ = s.value("NotShowIn").split(';', Qt::SkipEmptyParts);
            bool shown = !hidden;
            if (!only.isEmpty()) {
                shown = shown && std::any_of(only.begin(), only.end(),
                                             [](const QString &d) { return kDesktops.contains(d); });
            }
            if (std::any_of(not_.begin(), not_.end(), [](const QString &d) { return kDesktops.contains(d); })) {
                shown = false;
            }
            if (!shown) {
                byId.remove(id);
                // A hidden window can still want the dark status bar (setup).
                if (s.value("X-WildOS-Appearance") == "dark") {
                    darkHidden.insert(id);
                }
                continue;
            }
            App app;
            app.id = id;
            app.name = localized(s, "Name");
            app.themeIcon = s.value("Icon");
            app.path = fi.absoluteFilePath();
            app.iconKey = kIconKeys.value(id);
            app.appId = s.value("StartupWMClass", id);
            app.exec = s.value("Exec");
            app.workDir = s.value("Path");
            app.platform = s.value("X-WildOS-App") == "true";
            app.ownScope = !s.value("X-Flatpak").isEmpty();
            app.actions = s.value("Actions").split(';', Qt::SkipEmptyParts);
            // Android apps stay upright: Waydroid's display driver asks for
            // a part of its old buffer as the screen turns, the compositor
            // disconnects it for that, and every Android app after it opens
            // black until Android restarts (2026-11-27).
            app.portraitOnly = s.value("X-WildOS-Orientation") == "portrait" || isAndroidApp(id);
            app.alwaysDark = s.value("X-WildOS-Appearance") == "dark";
            byId.insert(id, app);
        }
    }

    // Wild OS Settings replaces GNOME's; keep one Settings in All apps.
    if (byId.contains("org.wildos.Settings")) {
        byId.remove("org.gnome.Settings");
        byId.remove("gnome-control-center");
    }

    QList<App> apps = byId.values();
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(apps.begin(), apps.end(), [&](const App &a, const App &b) {
        return collator.compare(a.name, b.name) < 0;
    });

    beginResetModel();
    m_apps = apps;
    m_darkHidden = darkHidden;
    endResetModel();
    emit countChanged();
}

int AppModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_apps.size();
}

QString AppModel::iconSource(const App &app) const
{
    if (!app.iconKey.isEmpty()) {
        return "qrc:/qt/qml/WildShell/assets/icons/" + app.iconKey + ".svg";
    }
    // "&tile": a platform app's icon is a whole tile of its own, as is an
    // Android app's (drawn in its launcher shape by Android), and
    // AppIcon.qml draws it as one rather than shrunk onto another.
    return "image://appicon/" + app.themeIcon + "?" + QString::number(m_iconGeneration)
        + (app.platform || isAndroidApp(app.id) ? "&tile" : "");
}

QVariant AppModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_apps.size()) {
        return {};
    }
    const App &a = m_apps.at(index.row());
    switch (role) {
    case IdRole: return a.id;
    case NameRole: return a.name;
    case IconRole: return iconSource(a);
    case AppIdRole: return a.appId;
    case IconKeyRole: return a.iconKey;
    }
    return {};
}

QHash<int, QByteArray> AppModel::roleNames() const
{
    return {{IdRole, "appKey"}, {NameRole, "name"}, {IconRole, "icon"}, {AppIdRole, "appId"},
            {IconKeyRole, "iconKey"}};
}

const App *AppModel::find(const QString &idOrAppId) const
{
    const QString ours = kReplacedBy.value(idOrAppId);
    if (!ours.isEmpty() && idOrAppId != ours) {
        if (const App *a = find(ours)) {
            return a;
        }
    }
    for (const App &a : m_apps) {
        if (a.id == idOrAppId || a.appId == idOrAppId
            || a.id.compare(idOrAppId, Qt::CaseInsensitive) == 0) {
            return &a;
        }
    }
    // Some apps name their window after the program, not the desktop file
    // ("zignal" for org.wildos.Zignal) and give no StartupWMClass.
    for (const App &a : m_apps) {
        const QString program = a.exec.section(' ', 0, 0).section('/', -1);
        if (a.id.section('.', -1).compare(idOrAppId, Qt::CaseInsensitive) == 0
            || program.compare(idOrAppId, Qt::CaseInsensitive) == 0) {
            return &a;
        }
    }
    return nullptr;
}

QString AppModel::desktopId(const QString &idOrAppId) const
{
    const App *a = find(idOrAppId);
    return a ? a->id : idOrAppId;
}

QString AppModel::icon(const QString &idOrAppId) const
{
    // A window or notification that has not said which app it is yet: no
    // icon, rather than asking the provider for one with no name.
    if (idOrAppId.isEmpty()) {
        return {};
    }
    const App *a = find(idOrAppId);
    if (!a) {
        // What portals and the Store's sandbox call an app is not always its
        // desktop id: "org.wildos.Maps.desktop", or the systemd scope it runs
        // in ("app-wild-org.wildos.Maps-1234.scope").
        QString id = idOrAppId;
        id.remove(QRegularExpression(QStringLiteral("\\.(desktop|scope)$")));
        const QRegularExpression scope(QStringLiteral("^app-(?:[^-]+-)?([^-]+)-\\d+$"));
        const auto m = scope.match(id);
        a = find(m.hasMatch() ? m.captured(1) : id);
        if (!a) {
            return "image://appicon/" + (m.hasMatch() ? m.captured(1) : id);
        }
    }
    return iconSource(*a);
}

QString AppModel::name(const QString &idOrAppId) const
{
    const App *a = find(idOrAppId);
    return a ? a->name : idOrAppId;
}

QString AppModel::appIdFor(const QString &id) const
{
    const App *a = find(id);
    return a ? a->appId : id;
}

bool AppModel::installed(const QString &id) const
{
    return find(id) != nullptr;
}

bool AppModel::androidAvailable() const
{
    return !QStandardPaths::findExecutable(QStringLiteral("waydroid")).isEmpty();
}

void AppModel::stopAndroid()
{
    if (androidUnit()) {
        QProcess::startDetached(QStringLiteral("systemctl"),
                                {QStringLiteral("--user"), QStringLiteral("stop"), QStringLiteral("wildos-android.service")});
    } else if (androidAvailable()) {
        QProcess::startDetached(QStringLiteral("waydroid"), {QStringLiteral("session"), QStringLiteral("stop")});
    }
}

void AppModel::freezeAndroid(bool frozen)
{
    // Waydroid freezes Android only when none of its windows exists, and
    // an Android app left in Recent apps kept one: Android then ran flat
    // out with the screen off (F-Droid and Mercurygram at two to four
    // cores, the phone hot in standby, 2026-11-28). Not activating: a
    // stopped Android is not woken just to be frozen.
    DBusAsync::call(QDBusConnection::systemBus(), QStringLiteral("id.waydro.Container"),
                    QStringLiteral("/ContainerManager"), QStringLiteral("id.waydro.ContainerManager"),
                    frozen ? QStringLiteral("Freeze") : QStringLiteral("Unfreeze"), {}, nullptr, {}, false);
}

bool AppModel::androidUnit()
{
    return QFileInfo::exists(QStringLiteral("/usr/lib/systemd/user/wildos-android.service"));
}

bool AppModel::rotates(const QString &idOrAppId) const
{
    const App *a = find(idOrAppId);
    return !a || !a->portraitOnly;
}

bool AppModel::alwaysDark(const QString &idOrAppId) const
{
    const App *a = find(idOrAppId);
    return (a && a->alwaysDark) || m_darkHidden.contains(idOrAppId);
}

// Runs an Exec line in the app's own scope. Field codes for files and URLs
// have nothing to stand for when the app is started from home, so they go;
// the rest are filled in as the desktop entry specification says.
// DBusActivatable apps are started by their Exec line too: activated
// through D-Bus they would land in dbus-daemon's cgroup, not their scope.
bool AppModel::launchApp(const App &app, const QString &exec)
{
    QStringList args;
    for (const QString &arg : QProcess::splitCommand(exec)) {
        if (arg == "%i") {
            if (!app.themeIcon.isEmpty()) {
                args << "--icon" << app.themeIcon;
            }
        } else if (arg == "%c") {
            args << app.name;
        } else if (arg == "%k") {
            args << app.path;
        } else if (arg.size() == 2 && arg.startsWith('%') && arg != "%%") {
            continue;
        } else {
            args << QString(arg).replace("%%", "%");
        }
    }
    if (args.isEmpty()) {
        return false;
    }
    QString program = args.takeFirst();
    // An Android app starts Android first, as a unit of its own
    // (wildos-android.service), and is opened once Android has started:
    // left to `waydroid app launch`, Android ran inside the launch process
    // and outlived being stopped, and a launch while Android was still
    // starting gave up quietly.
    static const QString androidLaunch = QStringLiteral("/usr/libexec/wildos-android/launch");
    if (isAndroidApp(app.id) && QFileInfo(program).fileName() == QLatin1String("waydroid")
        && QFileInfo::exists(androidLaunch)) {
        // Not in an app scope: the app itself runs in Waydroid's container,
        // and wildos-perfd froze the empty scope, launcher and all, while
        // Android was still starting (2026-11-27).
        return QProcess::startDetached(androidLaunch, args, QDir::homePath());
    }
    // A sideloaded Flatpak makes its own app-flatpak scope; a second one
    // around it would only race with it.
    if (app.ownScope) {
        return QProcess::startDetached(program, args, app.workDir.isEmpty() ? QDir::homePath() : app.workDir);
    }
    return AppScope::launch(app.id, program, args, app.workDir);
}

void AppModel::launch(const QString &id)
{
    const App *a = find(id);
    if (!a) {
        return;
    }
    if (launchApp(*a, a->exec)) {
        emit launched(a->id);
    }
}

QString AppModel::iconKey(const QString &idOrAppId) const
{
    const App *a = find(idOrAppId);
    return a ? a->iconKey : QString();
}

QVariantList AppModel::actions(const QString &id) const
{
    QVariantList out;
    const App *a = find(id);
    if (!a) {
        return out;
    }
    for (const QString &action : a->actions) {
        const auto group = readDesktopEntry(a->path, "Desktop Action " + action);
        const QString name = localized(group, "Name");
        if (!name.isEmpty() && !group.value("Exec").isEmpty()) {
            out.append(QVariantMap{{"id", action}, {"name", name}});
        }
    }
    return out;
}

void AppModel::launchAction(const QString &id, const QString &action)
{
    const App *a = find(id);
    if (!a || !a->actions.contains(action)) {
        return;
    }
    const auto group = readDesktopEntry(a->path, "Desktop Action " + action);
    if (launchApp(*a, group.value("Exec"))) {
        emit launched(a->id);
    }
}

bool AppModel::removable(const QString &id) const
{
    const App *a = find(id);
    return a && a->platform;
}

void AppModel::uninstall(const QString &id)
{
    const App *a = find(id);
    if (!a || !a->platform) {
        return;
    }
    // wild-apps removes the app for this user only (D49); no administrator,
    // no password. The app's data stays unless it is asked to purge.
    const QString appKey = a->id;
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc, appKey](int code, QProcess::ExitStatus status) {
        emit uninstallFinished(appKey, status == QProcess::NormalExit && code == 0);
        proc->deleteLater();
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc, appKey](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            emit uninstallFinished(appKey, false);
            proc->deleteLater();
        }
    });
    proc->start("wild-apps", {"remove", appKey});
}

void AppModel::forceStop(const QString &idOrAppId)
{
    AppScope::stop(desktopId(idOrAppId));
}

// A Settings that is already running takes the arguments over D-Bus, as a
// second wild-settings would hand them on (wild-settings instance.cpp).
// Asking it directly saves starting a whole Qt process on the phone only
// for it to pass them along and quit, which made holding a tile slow.
void AppModel::openSettings(const QStringList &args)
{
    DBusAsync::call(QDBusConnection::sessionBus(), "org.wildos.Settings", "/org/wildos/Settings",
                    "org.wildos.Settings", "Open", {args, QString()}, this,
                    [args](const QDBusMessage &reply) {
                        if (reply.type() == QDBusMessage::ErrorMessage) {
                            AppScope::launch("org.wildos.Settings", "wild-settings", args);
                        }
                    },
                    false, 2000);
}

void AppModel::openAppInfo(const QString &id)
{
    const App *a = find(id);
    openSettings({"--app-info", a ? a->id : id});
}

void AppModel::openSettingsPage(const QString &page)
{
    openSettings({"--page", page});
}

QString AppModel::desktopIdForWindow(const QString &appId) const
{
    if (appId.isEmpty()) {
        return {};
    }
    for (const App &a : m_apps) {
        if (a.appId == appId || a.id == appId) {
            return a.id;
        }
    }
    for (const App &a : m_apps) {
        if (a.appId.compare(appId, Qt::CaseInsensitive) == 0 || a.id.compare(appId, Qt::CaseInsensitive) == 0) {
            return a.id;
        }
    }
    return appId;
}

QStringList AppModel::ids() const
{
    QStringList out;
    for (const App &a : m_apps) {
        out.append(a.id);
    }
    return out;
}
