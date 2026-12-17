#include "screenshot.h"

#include "toplevels.h"

#include <QBuffer>
#include <QClipboard>
#include <QtEndian>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QMimeData>
#include <QProcess>
#include <QScreen>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QtConcurrent>
#include <QtWaylandClient/private/qwaylandscreen_p.h>

Q_LOGGING_CATEGORY(lcShot, "wild.shell.screenshot", QtInfoMsg)

namespace {

const QString kMessages = QStringLiteral("org.wildos.Messages");

QString desktopFile(const QString &id)
{
    return QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id + ".desktop");
}

// The same slots, in the same order, as Photos' share sheet.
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

// Qt writes the screen's pixel density (pHYs) into every PNG; a screenshot
// keeps only its header, pixels and end.
QByteArray pixelsOnly(const QByteArray &png)
{
    static const QList<QByteArray> keep = {"IHDR", "PLTE", "IDAT", "IEND"};
    QByteArray out = png.left(8);
    qsizetype i = 8;
    while (i + 12 <= png.size()) {
        const quint32 length = qFromBigEndian<quint32>(png.constData() + i);
        const qsizetype total = 12 + qsizetype(length);
        if (i + total > png.size()) {
            return png;
        }
        if (keep.contains(png.mid(i + 4, 4))) {
            out += png.mid(i, total);
        }
        i += total;
    }
    return out;
}

QString screenshotDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/Screenshots";
}

} // namespace

ScreencopyManager::ScreencopyManager()
    : QWaylandClientExtensionTemplate<ScreencopyManager>(1)
{
    initialize();
}

Screenshot::Screenshot(QObject *parent)
    : QObject(parent)
{
    m_manager = new ScreencopyManager;
    m_manager->setParent(this);
}

void Screenshot::setBusy(bool busy)
{
    if (busy != m_busy) {
        m_busy = busy;
        emit busyChanged();
    }
}

void Screenshot::take()
{
    if (m_busy) {
        return;
    }
    QScreen *screen = QGuiApplication::primaryScreen();
    auto *waylandScreen = screen ? static_cast<QtWaylandClient::QWaylandScreen *>(screen->handle()) : nullptr;
    if (!m_manager->isActive() || !waylandScreen || !waylandScreen->output()) {
        qCWarning(lcShot, "the compositor offers no screen capture");
        emit failed(tr("Screenshots are not available"));
        return;
    }
    setBusy(true);
    QElapsedTimer clock;
    clock.start();
    // Version 1 of screencopy: one shared memory buffer, which is what
    // ThumbnailFrame (toplevels.h) takes.
    auto *frame = new ThumbnailFrame(m_manager->capture_output(0, waylandScreen->output()));
    frame->setParent(this);
    connect(frame, &ThumbnailFrame::finished, this, [this, frame, clock](const QImage &image) {
        frame->deleteLater();
        const int ms = int(clock.elapsed());
        qCInfo(lcShot, "captured %dx%d in %d ms", image.width(), image.height(), ms);
        if (image.isNull()) {
            setBusy(false);
            emit failed(tr("The screenshot could not be taken"));
            return;
        }
        emit captured(ms);
        save(image);
    });
}

void Screenshot::preview(int width)
{
    QScreen *screen = QGuiApplication::primaryScreen();
    auto *waylandScreen = screen ? static_cast<QtWaylandClient::QWaylandScreen *>(screen->handle()) : nullptr;
    if (!m_manager->isActive() || !waylandScreen || !waylandScreen->output()) {
        return;
    }
    auto *frame = new ThumbnailFrame(m_manager->capture_output(0, waylandScreen->output()));
    frame->setParent(this);
    connect(frame, &ThumbnailFrame::finished, this, [frame, width](const QImage &image) {
        frame->deleteLater();
        if (image.isNull()) {
            return;
        }
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/wildos";
        QDir().mkpath(dir);
        QSaveFile file(dir + "/home-preview.jpg");
        const QImage small = image.scaledToWidth(qBound(32, width, 540), Qt::SmoothTransformation);
        if (file.open(QIODevice::WriteOnly) && small.convertToFormat(QImage::Format_RGB32).save(&file, "JPEG", 70)) {
            file.commit();
            qCInfo(lcShot, "home preview %dx%d", small.width(), small.height());
        }
    });
}

void Screenshot::save(const QImage &image)
{
    const QString dir = screenshotDir();
    QDir().mkpath(dir);
    const QString path = uniquePath(dir, QDateTime::currentDateTime().toString("'Screenshot_'yyyyMMdd-HHmmss'.png'"));
    // Encoding a phone screen as PNG takes longer than a frame; the flash
    // runs meanwhile.
    auto *watcher = new QFutureWatcher<bool>(this);
    connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher, path] {
        watcher->deleteLater();
        setBusy(false);
        if (watcher->result()) {
            qCInfo(lcShot, "saved %s", qPrintable(path));
            emit taken(path);
        } else {
            emit failed(tr("The screenshot could not be saved"));
        }
    });
    watcher->setFuture(QtConcurrent::run([image, path] {
        // The screen has no transparency to keep, and RGB PNGs are smaller.
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        if (!image.convertToFormat(QImage::Format_RGB888).save(&buffer, "PNG")) {
            return false;
        }
        QFile out(path);
        return out.open(QIODevice::WriteOnly) && out.write(pixelsOnly(png)) > 0 && out.flush();
    }));
}

bool Screenshot::remove(const QString &path)
{
    if (!path.startsWith(screenshotDir() + "/")) {
        return false;
    }
    QFile f(path);
    return f.moveToTrash() || f.remove();
}

void Screenshot::edit(const QString &path)
{
    auto bus = QDBusConnection::sessionBus();
    if (bus.interface() && bus.interface()->isServiceRegistered("org.wildos.Photos")) {
        auto msg = QDBusMessage::createMethodCall("org.wildos.Photos", "/org/wildos/Photos", "org.wildos.Photos", "Show");
        msg << path;
        bus.call(msg, QDBus::NoBlock);
        return;
    }
    const QString desktop = desktopFile("org.wildos.Photos");
    if (desktop.isEmpty() || !QProcess::startDetached("gio", {"launch", desktop, path})) {
        emit finished(tr("Photos is not installed"), false);
    }
}

void Screenshot::refreshTargets()
{
    m_people.clear();
    m_apps.clear();
    // Recent conversations from Messages, read only.
    const QString db = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + "/wildos/messages/messages.db";
    if (QFile::exists(db)) {
        {
            QSqlDatabase conn = QSqlDatabase::addDatabase("QSQLITE", "screenshot-people");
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
        QSqlDatabase::removeDatabase("screenshot-people");
    }
    for (const AppSlot &s : kAppSlots) {
        for (const QString &id : s.ids) {
            if (!desktopFile(id).isEmpty()) {
                m_apps.append(QVariantMap{{"key", s.key}, {"name", s.name}, {"id", id}});
                break;
            }
        }
    }
    emit targetsChanged();
}

void Screenshot::sendTo(const QString &number, const QString &path)
{
    auto bus = QDBusConnection::sessionBus();
    if (bus.interface() && bus.interface()->isServiceRegistered(kMessages)) {
        auto msg = QDBusMessage::createMethodCall(kMessages, "/org/wildos/Messages", kMessages, "Compose");
        msg << number << QStringList{path};
        bus.call(msg, QDBus::NoBlock);
    } else if (!QProcess::startDetached("wild-messages", {"--compose", number, "--attach", path})) {
        emit finished(tr("Messages is not installed"), false);
        return;
    }
    emit finished({}, true);
}

void Screenshot::openIn(const QString &appId, const QString &path)
{
    if (appId == kMessages) {
        sendTo({}, path);
        return;
    }
    const QString desktop = desktopFile(appId);
    if (desktop.isEmpty()) {
        emit finished(tr("That app is not installed"), false);
        return;
    }
    bool started = false;
    if (appId.contains("Geary") || appId.contains("Evolution") || appId.contains("hunderbird")) {
        started = QProcess::startDetached("xdg-email", {"--attach", path});
    } else {
        started = QProcess::startDetached("gio", {"launch", desktop, path});
    }
    emit finished(started ? QString() : tr("Could not open the app"), started);
}

void Screenshot::copy(const QString &path)
{
    auto *mime = new QMimeData;
    mime->setUrls({QUrl::fromLocalFile(path)});
    mime->setImageData(QImage(path));
    QGuiApplication::clipboard()->setMimeData(mime);
    emit finished(tr("Screenshot copied"), true);
}

void Screenshot::saveToFiles(const QString &path)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    QDir().mkpath(dir);
    const bool ok = QFile::copy(path, uniquePath(dir, QFileInfo(path).fileName()));
    emit finished(ok ? tr("Saved to Downloads") : tr("Could not save to Downloads"), ok);
}

void Screenshot::print(const QString &path)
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
    const bool ok = QProcess::startDetached(lp, {"--", path});
    emit finished(ok ? tr("Sent to the printer") : tr("Could not print"), ok);
}
