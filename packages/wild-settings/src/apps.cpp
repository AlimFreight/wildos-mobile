#include "apps.h"

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <signal.h>
#include <unistd.h>

namespace {
const QString HELPER = "/usr/libexec/wild-settings/wild-settings-helper";

// Apps with a Wild OS pebble icon (assets/apps), as in wild-shell.
const QHash<QString, QString> kIconKeys = {
    {"org.gnome.Calls", "phone"}, {"sm.puri.Chatty", "messages"}, {"org.gnome.Chatty", "messages"},
    {"me.gapixels.Megapixels", "camera"}, {"org.postmarketos.Megapixels", "camera"},
    {"org.gnome.Snapshot", "camera"}, {"org.gnome.Loupe", "photos"}, {"firefox-esr", "browser"},
    {"org.gnome.Epiphany", "browser"}, {"org.gnome.Geary", "mail"}, {"org.gnome.Lollypop", "music"},
    {"org.gnome.Maps", "maps"}, {"org.gnome.Calendar", "calendar"}, {"org.gnome.Contacts", "contacts"},
    {"org.gnome.Software", "store"}, {"org.wildos.Store", "store"}, {"org.wildos.Settings", "settings"},
    {"org.gnome.Calculator", "calculator"}, {"org.gnome.clocks", "clock"},
    {"de.schmidhuberj.Portfolio", "files"}, {"dev.tchx84.Portfolio", "files"}, {"org.gnome.Nautilus", "files"},
    {"org.gnome.TextEditor", "notes"}, {"org.gnome.SoundRecorder", "voice"},
    {"org.wildos.Phone", "phone"}, {"org.wildos.Messages", "messages"}, {"org.wildos.Camera", "camera"},
    {"org.wildos.Photos", "photos"}, {"org.wildos.Files", "files"},
};

// Removing these would take the phone apart; App info offers no Uninstall.
const QStringList kProtectedPackages = {
    "wild-shell", "wild-settings", "wild-ui", "wildos-mobile-base", "wildos-mobile-branding",
    "wild-unlock", "phoc", "network-manager", "gnome-session-bin",
};

const QStringList kDesktops = {"Wild", "Phosh", "GNOME"};

QHash<QString, QString> readDesktopEntry(const QString &path)
{
    QHash<QString, QString> entry;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return entry;
    }
    bool inEntry = false;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith('[')) {
            inEntry = line == "[Desktop Entry]";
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

QString localized(const QHash<QString, QString> &e, const QString &key)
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

QString run(const QString &program, const QStringList &args, int timeout = 4000)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(timeout) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        return {};
    }
    return QString::fromUtf8(p.readAllStandardOutput());
}

QString humanSize(qint64 bytes)
{
    return QLocale(QLocale::English, QLocale::UnitedKingdom).formattedDataSize(bytes, 0, QLocale::DataSizeSIFormat);
}

// A Store app's folder (wild-apps, D102): ~/.local/share/wildos/apps/ID.
QString storeAppDir(const QString &id)
{
    return QDir::homePath() + "/.local/share/wildos/apps/" + id;
}

qint64 directorySize(const QString &path)
{
    qint64 total = 0;
    QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        total += it.nextFileInfo().size();
    }
    return total;
}

// Reads [Group] key=a;b; lists from flatpak's permission output.
QHash<QString, QStringList> parseKeyFile(const QString &text, const QString &group)
{
    QHash<QString, QStringList> out;
    bool in = false;
    for (const QString &raw : text.split('\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith('[')) {
            in = line == "[" + group + "]";
            continue;
        }
        const int eq = line.indexOf('=');
        if (in && eq > 0) {
            out.insert(line.left(eq), line.mid(eq + 1).split(';', Qt::SkipEmptyParts));
        }
    }
    return out;
}
} // namespace

AppList::AppList(QObject *parent)
    : QAbstractListModel(parent)
{
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(500);
    connect(&m_reloadTimer, &QTimer::timeout, this, &AppList::reload);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reloadTimer, qOverload<>(&QTimer::start));
    reload();
}

void AppList::reload()
{
    QHash<QString, App> byId;
    const QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (auto it = dirs.crbegin(); it != dirs.crend(); ++it) {
        QDir dir(*it);
        if (!dir.exists()) {
            continue;
        }
        if (!m_watcher.directories().contains(dir.absolutePath())) {
            m_watcher.addPath(dir.absolutePath());
        }
        for (const QFileInfo &fi : dir.entryInfoList({"*.desktop"}, QDir::Files)) {
            const auto s = readDesktopEntry(fi.absoluteFilePath());
            const QString id = fi.completeBaseName();
            bool shown = s.value("NoDisplay") != "true" && s.value("Hidden") != "true"
                && s.value("Type") == "Application";
            const QStringList only = s.value("OnlyShowIn").split(';', Qt::SkipEmptyParts);
            const QStringList notIn = s.value("NotShowIn").split(';', Qt::SkipEmptyParts);
            if (!only.isEmpty()) {
                shown = shown && std::any_of(only.begin(), only.end(), [](const QString &d) { return kDesktops.contains(d); });
            }
            if (std::any_of(notIn.begin(), notIn.end(), [](const QString &d) { return kDesktops.contains(d); })) {
                shown = false;
            }
            if (!shown) {
                byId.remove(id);
                continue;
            }
            App app;
            app.id = id;
            app.name = localized(s, "Name");
            app.path = fi.absoluteFilePath();
            app.exec = s.value("Exec");
            app.themeIcon = s.value("Icon");
            app.iconKey = kIconKeys.value(id);
            app.flatpak = s.value("X-Flatpak");
            app.platform = s.value("X-WildOS-App") == "true";
            app.mimeTypes = s.value("MimeType").split(QLatin1Char(';'), Qt::SkipEmptyParts);
            app.categories = s.value("Categories").split(QLatin1Char(';'), Qt::SkipEmptyParts);
            byId.insert(id, app);
        }
    }
    // Our Settings stands in for GNOME's.
    if (byId.contains("org.wildos.Settings")) {
        byId.remove("org.gnome.Settings");
        byId.remove("gnome-control-center");
    }
    QList<App> apps = byId.values();
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(apps.begin(), apps.end(), [&](const App &a, const App &b) { return collator.compare(a.name, b.name) < 0; });
    beginResetModel();
    m_apps = apps;
    endResetModel();
    emit countChanged();
}

int AppList::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_apps.size();
}

QString AppList::iconSource(const App &app)
{
    if (!app.iconKey.isEmpty()) {
        return "qrc:/qt/qml/WildSettings/assets/apps/" + app.iconKey + ".svg";
    }
    return "image://appicon/" + app.themeIcon;
}

QVariant AppList::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_apps.size()) {
        return {};
    }
    const App &a = m_apps.at(index.row());
    switch (role) {
    case IdRole: return a.id;
    case NameRole: return a.name;
    case IconRole: return iconSource(a);
    case FlatpakRole: return !a.flatpak.isEmpty();
    case StoreRole: return a.platform;
    }
    return {};
}

QHash<int, QByteArray> AppList::roleNames() const
{
    return {{IdRole, "appKey"}, {NameRole, "name"}, {IconRole, "icon"}, {FlatpakRole, "flatpak"}, {StoreRole, "store"}};
}

const AppList::App *AppList::find(const QString &id) const
{
    QString want = id;
    if (want.endsWith(".desktop")) {
        want.chop(8);
    }
    for (const App &a : m_apps) {
        if (a.id == want || a.flatpak == want || a.id.compare(want, Qt::CaseInsensitive) == 0) {
            return &a;
        }
    }
    return nullptr;
}

bool AppList::exists(const QString &id) const
{
    return find(id) != nullptr;
}

QString AppList::icon(const QString &id) const
{
    const App *a = find(id);
    return a ? iconSource(*a) : QString();
}

QString AppList::name(const QString &id) const
{
    const App *a = find(id);
    return a ? a->name : id;
}

QString AppList::packageOf(const App &app) const
{
    const QString out = run("dpkg-query", {"-S", app.path});
    const int colon = out.indexOf(':');
    return colon > 0 ? out.left(colon).section(',', 0, 0).trimmed() : QString();
}

QVariantMap AppList::info(const QString &id) const
{
    QVariantMap m;
    const App *a = find(id);
    if (!a) {
        return m;
    }
    m["id"] = a->id;
    m["name"] = a->name;
    m["icon"] = iconSource(*a);
    m["iconKey"] = a->iconKey;
    m["themeIcon"] = "image://appicon/" + a->themeIcon;
    // A store app's icon is a whole tile already (AppIcon's tiled).
    m["tiled"] = a->platform;
    m["sandboxed"] = !a->flatpak.isEmpty();
    m["running"] = running(id);

    QVariantList perms;
    if (a->platform) {
        // A Store app: sandboxed by wild-apps, asking for camera, microphone
        // and location only if its manifest names them, its answers kept in
        // the same portal permission store as Flatpak apps'.
        const QString dir = storeAppDir(a->id);
        QFile f(dir + "/current/manifest.json");
        const QJsonObject manifest = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
        QStringList declared;
        for (const QJsonValue &v : manifest.value("permissions").toArray()) {
            declared << v.toString();
        }
        QFile repoFile(dir + "/repo");
        const QString repo = repoFile.open(QIODevice::ReadOnly) ? QString::fromUtf8(repoFile.readAll()).trimmed() : QString();
        m["version"] = manifest.value("version").toString();
        m["size"] = humanSize(directorySize(QFileInfo(dir + "/current").canonicalFilePath()));
        m["source"] = repo.isEmpty() || repo == "wildos" ? tr("From the Store") : tr("From %1").arg(repo);
        m["trusted"] = repo.isEmpty() || repo == "wildos";
        m["removable"] = true;
        m["store"] = true;
        m["sandboxed"] = true;
        m["package"] = a->id;
        auto asks = [&](const QString &key, const QString &icon, const QString &title) {
            QVariantMap p{{"key", key}, {"icon", icon}, {"title", title}};
            if (declared.contains(key)) {
                p["portal"] = true;
            } else {
                p["value"] = tr("Not asked for");
            }
            perms << p;
        };
        asks("camera", "camera", tr("Camera"));
        asks("microphone", "microphone", tr("Microphone"));
        asks("location", "location", tr("Location"));
        perms << QVariantMap{{"key", "network"}, {"icon", "globe"}, {"title", tr("Internet")},
                             {"value", declared.contains("network") ? tr("Allowed") : tr("Off")}};
        const bool files = std::any_of(declared.cbegin(), declared.cend(), [](const QString &d) { return d.startsWith("files:"); });
        perms << QVariantMap{{"key", "files"}, {"icon", "folder"}, {"title", tr("Files")},
                             {"value", files ? tr("Only what you pick") : tr("Off")}};
    } else if (!a->flatpak.isEmpty()) {
        const QString infoText = run("flatpak", {"info", a->flatpak});
        auto field = [&](const QString &name) {
            const auto r = QRegularExpression("^\\s*" + name + ":\\s*(.+)$", QRegularExpression::MultilineOption).match(infoText);
            return r.hasMatch() ? r.captured(1).trimmed() : QString();
        };
        const QString origin = field("Origin");
        m["version"] = field("Version");
        m["size"] = field("Installed");
        m["source"] = origin == "wildos" ? tr("Made for Wild OS") : origin == "flathub" ? tr("From Flathub") : origin;
        m["trusted"] = origin == "wildos";
        m["removable"] = true;
        m["package"] = a->flatpak;

        const QString metadata = run("flatpak", {"info", "--show-permissions", a->flatpak});
        const auto ctx = parseKeyFile(metadata, "Context");
        const auto session = parseKeyFile(metadata, "Session Bus Policy");
        const QStringList shared = ctx.value("shared");
        const QStringList sockets = ctx.value("sockets");
        const QStringList devices = ctx.value("devices");
        const QStringList fs = ctx.value("filesystems");
        auto talks = [&](const QString &prefix) {
            for (auto it = session.cbegin(); it != session.cend(); ++it) {
                if (it.key().startsWith(prefix)) return true;
            }
            return false;
        };
        QString files = tr("Off");
        if (fs.contains("host") || fs.contains("home") || fs.contains("host-os")) {
            files = tr("All your files");
        } else if (!fs.isEmpty()) {
            files = tr("Some folders");
        }
        perms << QVariantMap{{"key", "contacts"}, {"icon", "person"}, {"title", tr("Contacts")},
                             {"value", talks("org.gnome.evolution.dataserver") ? tr("Allowed") : tr("Off")}};
        perms << QVariantMap{{"key", "microphone"}, {"icon", "microphone"}, {"title", tr("Microphone")},
                             {"portal", !devices.contains("all")},
                             {"value", devices.contains("all") ? tr("Allowed") : QString()}};
        perms << QVariantMap{{"key", "camera"}, {"icon", "camera"}, {"title", tr("Camera")},
                             {"portal", !devices.contains("all")},
                             {"value", devices.contains("all") ? tr("Allowed") : QString()}};
        perms << QVariantMap{{"key", "location"}, {"icon", "location"}, {"title", tr("Location")}, {"portal", true}};
        perms << QVariantMap{{"key", "network"}, {"icon", "globe"}, {"title", tr("Internet")},
                             {"value", shared.contains("network") ? tr("Allowed") : tr("Off")}};
        perms << QVariantMap{{"key", "files"}, {"icon", "folder"}, {"title", tr("Files")}, {"value", files}};
        Q_UNUSED(sockets);
    } else {
        const QString pkg = packageOf(*a);
        m["package"] = pkg;
        QString version, size;
        bool essential = false;
        if (!pkg.isEmpty()) {
            const QStringList f = run("dpkg-query", {"-W", "-f=${Version}\t${Installed-Size}\t${Essential}\t${Priority}", pkg}).split('\t');
            version = f.value(0).section(':', -1).section('-', 0, 0).section('+', 0, 0);
            size = f.value(1).isEmpty() ? QString() : humanSize(f.value(1).toLongLong() * 1024);
            essential = f.value(2) == "yes" || f.value(3) == "required" || f.value(3) == "important";
        }
        m["version"] = version;
        m["size"] = size;
        const bool ours = pkg.startsWith("wild");
        m["source"] = ours ? tr("Part of Wild OS") : pkg.isEmpty() ? tr("Installed locally") : tr("From Debian");
        m["trusted"] = ours;
        m["removable"] = !pkg.isEmpty() && !essential && !ours && !kProtectedPackages.contains(pkg);
        // Not sandboxed: it can reach what your account can. Camera,
        // microphone and location still obey the switches in Privacy.
        perms << QVariantMap{{"key", "files"}, {"icon", "folder"}, {"title", tr("Files")}, {"value", tr("All your files")}};
        perms << QVariantMap{{"key", "network"}, {"icon", "globe"}, {"title", tr("Internet")}, {"value", tr("Allowed")}};
        perms << QVariantMap{{"key", "microphone"}, {"icon", "microphone"}, {"title", tr("Microphone")}, {"system", true}};
        perms << QVariantMap{{"key", "camera"}, {"icon", "camera"}, {"title", tr("Camera")}, {"system", true}};
        perms << QVariantMap{{"key", "location"}, {"icon", "location"}, {"title", tr("Location")}, {"system", true}};
    }
    m["permissions"] = perms;
    return m;
}

QList<qint64> AppList::pidsFor(const App &app) const
{
    QList<qint64> pids;
    if (!app.flatpak.isEmpty()) {
        for (const QString &line : run("flatpak", {"ps", "--columns=pid,application"}).split('\n')) {
            const QStringList f = line.simplified().split(' ');
            if (f.size() >= 2 && f.at(1) == app.flatpak) {
                pids << f.at(0).toLongLong();
            }
        }
        return pids;
    }
    QStringList args = QProcess::splitCommand(app.exec);
    args.removeIf([](const QString &s) { return s.startsWith('%') || s.contains('='); });
    if (args.isEmpty()) {
        return pids;
    }
    QString program = args.first();
    if (program == "env" && args.size() > 1) {
        program = args.at(1);
    }
    const QString base = QFileInfo(program).fileName();
    const uint me = getuid();
    QDir proc("/proc");
    for (const QString &entry : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false;
        const qint64 pid = entry.toLongLong(&ok);
        if (!ok || pid == getpid()) {
            continue;
        }
        QFileInfo dirInfo(proc.filePath(entry));
        if (dirInfo.ownerId() != me) {
            continue;
        }
        QFile cmd(proc.filePath(entry + "/cmdline"));
        QFile comm(proc.filePath(entry + "/comm"));
        if (!cmd.open(QIODevice::ReadOnly) || !comm.open(QIODevice::ReadOnly)) {
            continue;
        }
        // comm is the program or, for a script, the script's name; the
        // kernel cuts it to 15 characters.
        const QString name = QString::fromLocal8Bit(comm.readAll().trimmed());
        const QByteArray arg0 = cmd.readAll().split('\0').value(0);
        if (name == base.left(15) || QFileInfo(QString::fromLocal8Bit(arg0)).fileName() == base) {
            pids << pid;
        }
    }
    return pids;
}

bool AppList::running(const QString &id) const
{
    const App *a = find(id);
    return a && !pidsFor(*a).isEmpty();
}

void AppList::open(const QString &id)
{
    const App *a = find(id);
    if (a) {
        QProcess::startDetached("gio", {"launch", a->path});
    }
}

void AppList::stop(const QString &id)
{
    const App *a = find(id);
    if (!a) {
        return;
    }
    if (!a->flatpak.isEmpty()) {
        QProcess::startDetached("flatpak", {"kill", a->flatpak});
        return;
    }
    for (qint64 pid : pidsFor(*a)) {
        ::kill(pid_t(pid), SIGTERM);
    }
}

void AppList::uninstall(const QString &id)
{
    const App *a = find(id);
    if (!a || !m_busy.isEmpty()) {
        return;
    }
    const QString appKey = a->id;
    auto *proc = new QProcess(this);
    m_busy = appKey;
    emit busyChanged();
    connect(proc, &QProcess::finished, this, [this, proc, appKey](int code, QProcess::ExitStatus status) {
        const bool ok = status == QProcess::NormalExit && code == 0;
        QString message;
        if (!ok) {
            message = code == 126 || code == 127 ? tr("Wild OS could not get permission to remove it.")
                                                 : QString::fromUtf8(proc->readAllStandardError()).trimmed().section('\n', -1);
        }
        m_busy.clear();
        emit busyChanged();
        emit uninstalled(appKey, ok, message);
        proc->deleteLater();
        reload();
    });
    // A tool that is not there never finishes; say so instead of spinning.
    connect(proc, &QProcess::errorOccurred, this, [this, proc, appKey](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) {
            return;
        }
        m_busy.clear();
        emit busyChanged();
        emit uninstalled(appKey, false, tr("Wild OS could not run the tool that removes apps."));
        proc->deleteLater();
    });
    if (a->platform) {
        // Store apps are the person's own: wild-apps removes them for this
        // user, no administrator needed. Their data stays, as the sheet says.
        proc->start("wild-apps", {"remove", appKey});
    } else if (!a->flatpak.isEmpty()) {
        const bool user = a->path.startsWith(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
        proc->start("flatpak", {"uninstall", user ? "--user" : "--system", "--noninteractive", "-y", a->flatpak});
    } else {
        const QString pkg = packageOf(*a);
        if (pkg.isEmpty() || kProtectedPackages.contains(pkg)) {
            proc->deleteLater();
            m_busy.clear();
            emit busyChanged();
            emit uninstalled(appKey, false, tr("This app is part of Wild OS and cannot be removed."));
            return;
        }
        proc->start("pkexec", {HELPER, "remove", pkg});
    }
}

namespace {
// The MIME types and URL schemes each default stands for. Camera has no
// freedesktop type, so Wild OS names one; the shell's camera shortcut
// opens its default (docs/settings-keys.md).
const QHash<QString, QStringList> kRoleTypes = {
    {"browser", {"x-scheme-handler/http", "x-scheme-handler/https", "text/html"}},
    {"phone", {"x-scheme-handler/tel"}},
    {"messages", {"x-scheme-handler/sms", "x-scheme-handler/smsto", "x-scheme-handler/mms"}},
    {"camera", {"x-scheme-handler/x-wildos-camera"}},
};

QString mimeappsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/mimeapps.list";
}

// [Default Applications] of a mimeapps.list: type -> first desktop id.
QHash<QString, QString> readDefaults(const QString &path)
{
    QHash<QString, QString> out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return out;
    }
    bool in = false;
    for (const QString &raw : QString::fromUtf8(f.readAll()).split('\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith('[')) {
            in = line == "[Default Applications]";
            continue;
        }
        const int eq = line.indexOf('=');
        if (in && eq > 0) {
            out.insert(line.left(eq).trimmed(), line.mid(eq + 1).split(';', Qt::SkipEmptyParts).value(0).trimmed());
        }
    }
    return out;
}
} // namespace

QVariantMap AppList::describe(const QString &id) const
{
    const App *a = find(id);
    if (!a) {
        return {};
    }
    return {{"id", a->id}, {"name", a->name}, {"icon", iconSource(*a)}};
}

QVariantList AppList::candidates(const QString &role) const
{
    QVariantList out;
    for (const App &a : m_apps) {
        bool ok = false;
        if (role == "camera") {
            ok = a.iconKey == "camera" || a.mimeTypes.contains("x-scheme-handler/x-wildos-camera");
        } else if (role == "browser") {
            ok = a.mimeTypes.contains("x-scheme-handler/http") || a.mimeTypes.contains("x-scheme-handler/https")
                || a.categories.contains("WebBrowser");
        } else if (role == "phone") {
            ok = a.mimeTypes.contains("x-scheme-handler/tel");
        } else if (role == "messages") {
            ok = a.mimeTypes.contains("x-scheme-handler/sms") || a.iconKey == "messages";
        }
        if (ok) {
            out << describe(a.id);
        }
    }
    return out;
}

QString AppList::defaultApp(const QString &role) const
{
    const QStringList types = kRoleTypes.value(role);
    if (types.isEmpty()) {
        return {};
    }
    const QVariantList cands = candidates(role);
    auto isCandidate = [&](const QString &id) {
        return std::any_of(cands.begin(), cands.end(), [&](const QVariant &v) { return v.toMap().value("id") == id; });
    };
    // The user's choice first, then the system's.
    QStringList files{mimeappsPath()};
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation)) {
        files << d + "/mimeapps.list";
    }
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
        files << d + "/mimeapps.list";
    }
    for (const QString &file : files) {
        QString id = readDefaults(file).value(types.first());
        if (id.endsWith(".desktop")) {
            id.chop(8);
        }
        if (!id.isEmpty() && isCandidate(id)) {
            return id;
        }
    }
    // With nothing chosen, a lone candidate is the default in practice.
    return cands.size() == 1 ? cands.first().toMap().value("id").toString() : QString();
}

void AppList::setDefaultApp(const QString &role, const QString &id)
{
    const QStringList types = kRoleTypes.value(role);
    if (types.isEmpty() || !find(id)) {
        return;
    }
    const QString path = mimeappsPath();
    QFile f(path);
    QStringList lines;
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        lines = QString::fromUtf8(f.readAll()).split('\n');
        f.close();
    }
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty()) {
        lines.removeLast();
    }
    int section = lines.indexOf("[Default Applications]");
    if (section < 0) {
        if (!lines.isEmpty()) {
            lines << QString();
        }
        lines << "[Default Applications]";
        section = lines.size() - 1;
    }
    for (const QString &type : types) {
        const QString entry = type + "=" + id + ".desktop;";
        int end = section + 1;
        bool done = false;
        for (; end < lines.size() && !lines.at(end).trimmed().startsWith('['); ++end) {
            if (lines.at(end).trimmed().startsWith(type + "=")) {
                lines[end] = entry;
                done = true;
                break;
            }
        }
        if (!done) {
            while (end > section + 1 && lines.at(end - 1).trimmed().isEmpty()) {
                --end;
            }
            lines.insert(end, entry);
        }
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        f.write((lines.join('\n') + '\n').toUtf8());
    }
    emit defaultsChanged();
}

QVariantList AppList::withPermission(const QString &permission, bool prefix) const
{
    QVariantList out;
    for (const App &a : m_apps) {
        if (!a.platform) {
            continue;
        }
        QFile f(storeAppDir(a.id) + "/current/manifest.json");
        if (!f.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QJsonArray perms = QJsonDocument::fromJson(f.readAll()).object().value("permissions").toArray();
        // No permission named: every Store app.
        const bool has = permission.isEmpty() || std::any_of(perms.begin(), perms.end(), [&](const QJsonValue &v) {
            return prefix ? v.toString().startsWith(permission) : v.toString() == permission;
        });
        if (has) {
            out << describe(a.id);
        }
    }
    std::sort(out.begin(), out.end(), [](const QVariant &x, const QVariant &y) {
        return x.toMap().value("name").toString().localeAwareCompare(y.toMap().value("name").toString()) < 0;
    });
    return out;
}

QVariantList AppList::all() const
{
    QVariantList out;
    for (const App &a : m_apps) {
        out << describe(a.id);
    }
    std::sort(out.begin(), out.end(), [](const QVariant &x, const QVariant &y) {
        return x.toMap().value("name").toString().localeAwareCompare(y.toMap().value("name").toString()) < 0;
    });
    return out;
}
