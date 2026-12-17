// Settings > Security and privacy > Show clipboard access: when an app
// reads what another app copied, a short notice says which. The compositor
// notes the reader in $XDG_RUNTIME_DIR/wildos/clipboard-read
// (wild-clipboard.c); this turns it into the notice.
#pragma once

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>

class AppModel;
class NotificationModel;

class ClipboardNotice : public QObject
{
    Q_OBJECT
public:
    ClipboardNotice(AppModel *apps, NotificationModel *notifications, QObject *parent = nullptr);

private:
    void changed();

    AppModel *m_apps;
    NotificationModel *m_notifications;
    QFileSystemWatcher m_watch;
    QString m_path;
    QHash<QString, QDateTime> m_lastTold;
};
