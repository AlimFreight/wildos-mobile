#include "updates.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>

namespace {
const QString HELPER = "/usr/libexec/wild-settings/wild-settings-helper";
const QString TOOL = "/usr/bin/wild-update";

// The last line a tool wrote to standard error: its own reason.
QString lastLine(const QByteArray &err)
{
    const QStringList lines = QString::fromUtf8(err).trimmed().split('\n', Qt::SkipEmptyParts);
    return lines.isEmpty() ? QString() : lines.last().trimmed();
}
const QString RUN_DIR = "/run/wildos-update";
const QString STATUS = RUN_DIR + "/status.json";
} // namespace

Updates::Updates(QObject *parent)
    : QObject(parent)
{
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &Updates::reload);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &Updates::reload);
    // The directory appears at start-up; until then, and while a download
    // is moving, look again now and then.
    m_poll.setInterval(2000);
    connect(&m_poll, &QTimer::timeout, this, &Updates::reload);
    reload();
}

void Updates::watch()
{
    if (QFileInfo(RUN_DIR).isDir() && !m_watcher.directories().contains(RUN_DIR)) {
        m_watcher.addPath(RUN_DIR);
    }
    // wild-update replaces the file on every write, which drops the watch.
    if (QFileInfo::exists(STATUS) && !m_watcher.files().contains(STATUS)) {
        m_watcher.addPath(STATUS);
    }
    const bool busy = m_state == "checking" || m_state == "downloading";
    if (!QFileInfo(RUN_DIR).isDir() || busy) {
        if (!m_poll.isActive()) {
            m_poll.start();
        }
    } else {
        m_poll.stop();
    }
}

void Updates::reload()
{
    QFile f(STATUS);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        if (!o.isEmpty()) {
            m_supported = true;
            const QJsonObject installed = o["installed"].toObject();
            m_installedName = installed["name"].toString();
            m_installedVersion = installed["version"].toString();
            m_previousVersion = o["previous"].toObject()["version"].toString();
            m_state = m_checking ? QStringLiteral("checking") : o["state"].toString("idle");
            m_progress = o["progress"].toInt();
            m_checked = o["checked"].toInteger();
            m_night = o["night"].toBool();
            m_mobile = o["mobile"].toBool();
            m_error = o["error"].toString();
            const QJsonObject update = o["update"].toObject();
            m_updateVersion = update["version"].toString();
            m_updateBytes = update["size"].toInteger();
            m_notes.clear();
            for (const QJsonValue &n : update["notes"].toArray()) {
                m_notes << n.toString();
            }
            const QJsonObject result = o["result"].toObject();
            const QString kind = result["kind"].toString();
            const qint64 when = result["when"].toInteger();
            // Said once, for a week after it happened.
            const bool recent = when > 0 && QDateTime::currentSecsSinceEpoch() - when < 7 * 86400;
            m_resultFailed = recent && kind == "rolled-back";
            if (recent && kind == "updated") {
                m_result = tr("Updated to %1.").arg(result["version"].toString());
            } else if (m_resultFailed) {
                m_result = tr("The update to %1 didn't start properly, so the phone went back to %2. "
                              "Nothing on it was lost.")
                               .arg(result["version"].toString(), result["back_to"].toString());
            } else {
                m_result.clear();
            }
        }
    } else {
        m_supported = toolAvailable();
        m_state = m_checking ? QStringLiteral("checking") : QStringLiteral("idle");
    }
    watch();
    emit changed();
}

QString Updates::updateSize() const
{
    if (m_updateBytes <= 0) {
        return QString();
    }
    return QLocale().formattedDataSize(m_updateBytes, 1, QLocale::DataSizeSIFormat);
}

QString Updates::lastChecked() const
{
    if (m_checked <= 0) {
        return tr("Never");
    }
    const QDateTime t = QDateTime::fromSecsSinceEpoch(m_checked);
    const qint64 days = t.date().daysTo(QDate::currentDate());
    if (days == 0) {
        return tr("Today at %1").arg(t.toString("HH:mm"));
    }
    if (days == 1) {
        return tr("Yesterday at %1").arg(t.toString("HH:mm"));
    }
    return QLocale().toString(t.date(), "dddd d MMMM");
}

bool Updates::toolAvailable() const
{
    return QFileInfo(TOOL).isExecutable();
}

QString Updates::summary() const
{
    if (!m_supported) {
        return tr("Not available on this build");
    }
    if (m_state == "checking") {
        return tr("Checking for updates");
    }
    if (m_checkStatus == "error") {
        return tr("Couldn't check");
    }
    if (m_checkStatus == "available" && m_found > 1) {
        return tr("%1 updates").arg(m_found);
    }
    if (m_state == "downloading") {
        return tr("Downloading, %1%").arg(m_progress);
    }
    if (m_state == "ready") {
        return tr("Restart to update");
    }
    if (!m_updateVersion.isEmpty()) {
        return tr("Update available");
    }
    if (m_checked <= 0) {
        return tr("Not checked yet");
    }
    const qint64 days = QDateTime::fromSecsSinceEpoch(m_checked).date().daysTo(QDate::currentDate());
    if (days == 0) {
        return tr("Up to date, checked today");
    }
    if (days == 1) {
        return tr("Up to date, checked yesterday");
    }
    return tr("Last checked %1").arg(QLocale().toString(QDateTime::fromSecsSinceEpoch(m_checked).date(), "d MMMM"));
}

void Updates::runHelper(const QStringList &args)
{
    if (!QFileInfo::exists(HELPER) || !QFileInfo::exists("/usr/bin/pkexec")) {
        m_helperError = tr("This needs the Wild OS settings helper, which is not installed.");
        emit changed();
        return;
    }
    m_helperError.clear();
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        if (status != QProcess::NormalExit || code != 0) {
            m_helperError = code == 126 || code == 127 ? tr("Wild OS could not get permission to do this.")
                                                       : tr("That didn't work. Try again in a moment.");
        }
        p->deleteLater();
        reload();
    });
    p->start("pkexec", QStringList{HELPER} + args);
}

void Updates::check()
{
    if (m_checking || m_state == "downloading" || !toolAvailable()) {
        return;
    }
    m_checking = true;
    m_state = "checking";
    m_toolError.clear();
    emit changed();
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        readCheck(p->readAllStandardOutput(), p->readAllStandardError(), status == QProcess::NormalExit ? code : -1);
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            readCheck({}, p->errorString().toUtf8(), -1);
            p->deleteLater();
        }
    });
    p->start(TOOL, {"check", "--json"});
}

void Updates::readCheck(const QByteArray &out, const QByteArray &err, int code)
{
    m_checking = false;
    const QJsonObject o = QJsonDocument::fromJson(out.trimmed()).object();
    const QString status = o["status"].toString();
    if (status == "up-to-date" || status == "available") {
        m_checkStatus = status;
        const QJsonArray updates = o["updates"].toArray();
        m_found = status == "available" ? qMax(1, int(updates.size())) : 0;
        m_updateVersion.clear();
        m_updateBytes = 0;
        m_notes.clear();
        if (!updates.isEmpty()) {
            const QJsonObject first = updates.first().toObject();
            m_updateVersion = first["version"].toString();
            m_updateBytes = first["size"].toInteger();
            for (const QJsonValue &n : first["notes"].toArray()) {
                m_notes << n.toString();
            }
        }
        m_toolError.clear();
    } else {
        // The tool's own words where it gave any: they say what went wrong
        // (no server set, no network, a bad signature).
        m_checkStatus = "error";
        m_found = 0;
        QString text = o["error"].toString();
        if (text.isEmpty()) {
            text = lastLine(err);
        }
        if (text.isEmpty()) {
            text = code < 0 ? tr("wild-update did not run.") : tr("wild-update stopped with code %1.").arg(code);
        }
        m_toolError = text;
    }
    const QString found = m_updateVersion;
    const qint64 bytes = m_updateBytes;
    const QStringList notes = m_notes;
    reload();
    // status.json, where wild-update keeps one, may lag the check just made.
    if (m_checkStatus != "error") {
        m_updateVersion = found;
        m_updateBytes = bytes;
        m_notes = notes;
        m_checked = QDateTime::currentSecsSinceEpoch();
    }
    emit changed();
}

void Updates::install()
{
    if (m_installing || !toolAvailable() || available() == 0) {
        return;
    }
    m_installing = true;
    m_toolError.clear();
    emit changed();
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        m_installing = false;
        if (status != QProcess::NormalExit || code != 0) {
            const QString err = lastLine(p->readAllStandardError());
            m_toolError = err.isEmpty() ? tr("The update was not installed.") : err;
        }
        p->deleteLater();
        reload();
    });
    p->start(TOOL, {"apply"});
}

void Updates::download()
{
    if (m_updateVersion.isEmpty() || m_state == "downloading" || m_state == "ready") {
        return;
    }
    m_state = "downloading";
    m_progress = 0;
    emit changed();
    runHelper({"update", "download"});
}

void Updates::restart()
{
    if (m_state != "ready") {
        return;
    }
    runHelper({"update", "restart"});
}

void Updates::setMobile(bool on)
{
    if (on == m_mobile) {
        return;
    }
    m_mobile = on;
    emit changed();
    runHelper({"update", "mobile", on ? "on" : "off"});
}

void Updates::setNight(bool on)
{
    if (on == m_night) {
        return;
    }
    m_night = on;
    emit changed();
    runHelper({"update", "night", on ? "on" : "off"});
}
