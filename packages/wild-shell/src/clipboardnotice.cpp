#include "clipboardnotice.h"

#include "apps.h"
#include "notifications.h"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>

ClipboardNotice::ClipboardNotice(AppModel *apps, NotificationModel *notifications, QObject *parent)
    : QObject(parent)
    , m_apps(apps)
    , m_notifications(notifications)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/wildos";
    QDir().mkpath(dir);
    m_path = dir + "/clipboard-read";
    m_watch.addPath(dir);
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, this, &ClipboardNotice::changed);
}

void ClipboardNotice::changed()
{
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    const QString app = QString::fromUtf8(f.readAll()).trimmed();
    f.close();
    QFile::remove(m_path);
    if (app.isEmpty() || !QSettings("wildos", "shell").value("privacy/clipboardNotice", true).toBool()) {
        return;
    }
    // One notice for a run of reads.
    const QDateTime now = QDateTime::currentDateTime();
    if (m_lastTold.value(app).isValid() && m_lastTold.value(app).secsTo(now) < 10) {
        return;
    }
    m_lastTold.insert(app, now);
    const QString name = m_apps->name(app).isEmpty() ? app : m_apps->name(app);
    m_notifications->Notify(tr("Clipboard"), 0, QStringLiteral("qrc:/qt/qml/WildShell/assets/icons/notes.svg"),
                            tr("%1 pasted from your clipboard").arg(name), QString(), {},
                            {{"urgency", QVariant::fromValue<uchar>(0)}}, 3000);
}
