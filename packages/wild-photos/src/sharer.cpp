#include "sharer.h"

#include "exif.h"
#include "library.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QProcess>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

namespace {

// An MP4 or MOV with a place in it: the ©xyz atom in its metadata. Read
// through a mapping, as a video can be hundreds of megabytes.
bool hasVideoLocation(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() == 0) {
        return false;
    }
    const uchar *data = f.map(0, f.size());
    if (!data) {
        return false;
    }
    static const QByteArray atom = QByteArray("\xa9" "xyz");
    const bool found = QByteArrayView(reinterpret_cast<const char *>(data), f.size()).indexOf(atom) >= 0;
    f.unmap(const_cast<uchar *>(data));
    return found;
}

const QString kMessagesService = QStringLiteral("org.wildos.Messages");

QString shareRoot()
{
    QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) {
        runtime = QDir::tempPath();
    }
    return runtime + "/wild-share";
}

QString desktopFile(const QString &id)
{
    return QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id + ".desktop");
}

// The share row's apps, in the board's order. Each lists the desktop ids
// that can fill the slot; the first installed one is used.
struct AppSlot {
    QString key;
    QString name;
    QStringList ids;
};
const QList<AppSlot> kAppSlots = {
    {"messages", QObject::tr("Messages"), {"org.wildos.Messages"}},
    {"mail", QObject::tr("Mail"), {"org.gnome.Geary", "org.gnome.Evolution", "thunderbird", "org.mozilla.Thunderbird"}},
    {"files", QObject::tr("Files"), {"org.gnome.Nautilus", "dev.tchx84.Portfolio", "de.schmidhuberj.Portfolio"}},
    {"notes", QObject::tr("Notes"), {"io.github.lainsce.Notejot", "org.gnome.Notes"}},
};

QString uniquePath(const QString &dir, const QString &name)
{
    const QFileInfo fi(name);
    QString candidate = dir + "/" + name;
    for (int n = 2; QFile::exists(candidate); n++) {
        candidate = QString("%1/%2 (%3).%4").arg(dir, fi.completeBaseName()).arg(n).arg(fi.suffix());
    }
    return candidate;
}

}

Sharer::Sharer(bool demo, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
    , m_settings("wildos", "share")
{
    cleanOldCopies();
    refresh();
}

bool Sharer::stripMetadata() const
{
    return m_settings.value("stripMetadata", true).toBool();
}

void Sharer::setStripMetadata(bool on)
{
    if (on == stripMetadata()) return;
    m_settings.setValue("stripMetadata", on);
    m_settings.sync();
    emit stripMetadataChanged();
}

void Sharer::refresh()
{
    m_people.clear();
    m_apps.clear();
    if (m_demo) {
        // Demo mode: the people and apps drawn on the Share board.
        const QList<QStringList> people = {{"Sam", "+447700900001"}, {"Ana", "+447700900002"},
                                           {"Jo", "+447700900003"}, {"Team", "+447700900004"}};
        for (const auto &p : people) {
            m_people.append(QVariantMap{{"name", p[0]}, {"number", p[1]}, {"tone", m_people.size()}});
        }
        for (const AppSlot &s : kAppSlots) {
            m_apps.append(QVariantMap{{"key", s.key}, {"name", s.name}, {"id", s.ids.first()}});
        }
        emit targetsChanged();
        return;
    }

    // Recent conversations from Messages, read only.
    const QString db = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + "/wildos/messages/messages.db";
    if (QFile::exists(db)) {
        {
            QSqlDatabase conn = QSqlDatabase::addDatabase("QSQLITE", "share-people");
            conn.setDatabaseName(db);
            conn.setConnectOptions("QSQLITE_OPEN_READONLY");
            if (conn.open()) {
                QSqlQuery q(conn);
                q.exec("SELECT number, name FROM threads ORDER BY updated DESC LIMIT 4");
                while (q.next()) {
                    const QString number = q.value(0).toString();
                    const QString name = q.value(1).toString();
                    m_people.append(QVariantMap{{"name", name.isEmpty() ? number : name}, {"number", number}});
                }
                conn.close();
            }
        }
        QSqlDatabase::removeDatabase("share-people");
    }

    for (const AppSlot &s : kAppSlots) {
        for (const QString &id : s.ids) {
            if (!desktopFile(id).isEmpty()) {
                m_apps.append(QVariantMap{{"key", s.key}, {"name", s.name}, {"id", id}});
                break;
            }
        }
    }
    // Store apps that take photos (their manifest names image/jpeg or
    // image/*, docs/platform.md "Share targets"), after the built-in slots.
    QProcess targets;
    targets.start("wild-apps", {"share-targets", "image/jpeg", "image/png"});
    if (targets.waitForFinished(5000) && targets.exitCode() == 0) {
        for (const QJsonValue &v : QJsonDocument::fromJson(targets.readAllStandardOutput()).array()) {
            const QJsonObject t = v.toObject();
            m_apps.append(QVariantMap{{"key", "platform"}, {"name", t.value("name").toString()},
                                      {"id", t.value("id").toString()},
                                      {"icon", QUrl::fromLocalFile(t.value("icon").toString()).toString()},
                                      {"platform", true}});
        }
    }
    emit targetsChanged();
}

void Sharer::cleanOldCopies()
{
    // Copies stay a day so the app they went to can still read them.
    QDir root(shareRoot());
    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-1);
    for (const QFileInfo &d : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (d.lastModified() < cutoff) {
            QDir(d.absoluteFilePath()).removeRecursively();
        }
    }
}

QStringList Sharer::prepare(const QStringList &paths, QString *error)
{
    if (!stripMetadata()) {
        return paths;
    }
    const QString dir = shareRoot() + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!QDir().mkpath(dir)) {
        *error = tr("Could not prepare the photos");
        return {};
    }
    QFile::setPermissions(shareRoot(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QStringList out;
    for (const QString &p : paths) {
        // Videos have no cleaner yet. The camera and the screen recorder
        // write no place into theirs, so they go as they are; one that has
        // a location in it (the ©xyz atom other phones add) is held back.
        if (PhotoLibrary::isVideoFile(p)) {
            if (hasVideoLocation(p)) {
                *error = tr("This video has where it was taken in it, which can't be removed yet. Turn off removing details to share it.");
                QDir(dir).removeRecursively();
                return {};
            }
            out.append(p);
            continue;
        }
        const QString dst = uniquePath(dir, Exif::cleanFileName(p));
        if (!Exif::writeClean(p, dst, error)) {
            QDir(dir).removeRecursively();
            return {};
        }
        out.append(dst);
    }
    return out;
}

void Sharer::sendTo(const QString &number, const QStringList &paths)
{
    QString error;
    const QStringList files = prepare(paths, &error);
    if (files.isEmpty()) {
        emit finished(error, false);
        return;
    }
    auto bus = QDBusConnection::sessionBus();
    if (bus.interface() && bus.interface()->isServiceRegistered(kMessagesService)) {
        auto msg = QDBusMessage::createMethodCall(kMessagesService, "/org/wildos/Messages",
                                                  kMessagesService, "Compose");
        msg << number << files;
        bus.call(msg, QDBus::NoBlock);
    } else {
        QStringList args = {"--compose", number};
        for (const QString &f : files) args << "--attach" << f;
        if (!QProcess::startDetached("wild-messages", args)) {
            emit finished(tr("Messages is not installed"), false);
            return;
        }
    }
    emit finished({}, true);
}

void Sharer::openIn(const QString &appId, const QStringList &paths)
{
    for (const QVariant &a : std::as_const(m_apps)) {
        if (a.toMap().value("id") == appId && a.toMap().value("platform").toBool()) {
            // A sandboxed Store app: the runtime copies the clean files into
            // its Shared folder and opens it there.
            QString error;
            const QStringList files = prepare(paths, &error);
            if (files.isEmpty()) {
                emit finished(error, false);
                return;
            }
            const bool started = QProcess::startDetached("wild-apps", QStringList{"share", appId} + files);
            emit finished(started ? QString() : tr("Could not open the app"), started);
            return;
        }
    }
    if (appId == kMessagesService) {
        sendTo({}, paths);
        return;
    }
    const QString desktop = desktopFile(appId);
    if (desktop.isEmpty()) {
        emit finished(tr("That app is not installed"), false);
        return;
    }
    QString error;
    const QStringList files = prepare(paths, &error);
    if (files.isEmpty()) {
        emit finished(error, false);
        return;
    }
    bool started = false;
    if (appId.contains("Geary") || appId.contains("Evolution") || appId.contains("hunderbird")) {
        QStringList args;
        for (const QString &f : files) args << "--attach" << f;
        started = QProcess::startDetached("xdg-email", args);
    } else {
        started = QProcess::startDetached("gio", QStringList{"launch", desktop} + files);
    }
    emit finished(started ? QString() : tr("Could not open the app"), started);
}

void Sharer::copy(const QStringList &paths)
{
    QString error;
    const QStringList files = prepare(paths, &error);
    if (files.isEmpty()) {
        emit finished(error, false);
        return;
    }
    auto *mime = new QMimeData;
    QList<QUrl> urls;
    for (const QString &f : files) urls.append(QUrl::fromLocalFile(f));
    mime->setUrls(urls);
    if (files.size() == 1) {
        // Pixels only, so pasting into a message carries no metadata either.
        mime->setImageData(QImage(files.first()));
    }
    QGuiApplication::clipboard()->setMimeData(mime);
    emit finished(files.size() == 1 ? tr("Photo copied") : tr("%1 photos copied").arg(files.size()), true);
}

void Sharer::saveToFiles(const QStringList &paths)
{
    QString error;
    const QStringList files = prepare(paths, &error);
    if (files.isEmpty()) {
        emit finished(error, false);
        return;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    QDir().mkpath(dir);
    for (const QString &f : files) {
        if (!QFile::copy(f, uniquePath(dir, QFileInfo(f).fileName()))) {
            emit finished(tr("Could not save to Downloads"), false);
            return;
        }
    }
    emit finished(tr("Saved to Downloads"), true);
}

void Sharer::print(const QStringList &paths)
{
    const QString lp = QStandardPaths::findExecutable("lp");
    bool printer = false;
    if (!lp.isEmpty()) {
        QProcess q;
        q.start("lpstat", {"-p"});
        printer = q.waitForFinished(3000) && q.readAllStandardOutput().contains("printer");
    }
    if (!printer) {
        emit finished(tr("No printer is set up"), false);
        return;
    }
    QString error;
    const QStringList files = prepare(paths, &error);
    if (files.isEmpty()) {
        emit finished(error, false);
        return;
    }
    const bool ok = QProcess::startDetached(lp, QStringList{"--"} + files);
    emit finished(ok ? tr("Sent to the printer") : tr("Could not print"), ok);
}
