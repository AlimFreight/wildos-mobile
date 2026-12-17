// org.freedesktop.Notifications server. Notifications land in the shade and
// pop in as a banner; nothing is kept once dismissed. The shade groups them
// by app, newest group first, so the list keeps each app's notifications
// next to each other.
#pragma once

#include <QAbstractListModel>
#include <QDBusContext>
#include <QDateTime>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

struct Notification {
    uint id;
    QString appName;
    QString appIcon;
    QString summary;
    QString body;
    QStringList actions;
    QString desktopEntry;
    QString group;
    QString replyPlaceholder;
    QDateTime time;
    // From a conversation the user marked as priority: sorts first and
    // comes through Do not disturb.
    bool priority = false;
    // Low urgency: the lock screen leaves it out under "Hide silent".
    bool silent = false;
};

class NotificationModel;

// What goes on the bus: only the freedesktop Notifications API, nothing of
// the list model behind it.
class NotificationServer : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    explicit NotificationServer(NotificationModel *model);

public slots:
    QStringList GetCapabilities();
    uint Notify(const QString &appName, uint replacesId, const QString &appIcon,
                const QString &summary, const QString &body, const QStringList &actions,
                const QVariantMap &hints, int timeout);
    void CloseNotification(uint id);
    QString GetServerInformation(QString &vendor, QString &version, QString &specVersion);

signals:
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString &actionKey);
    // KDE's inline reply extension, which Qt and GTK chat apps use.
    void NotificationReplied(uint id, const QString &text);

private:
    NotificationModel *m_model;
};

// org.wildos.Shell.Notifications at /org/wildos/Shell/Notifications, for
// the phone link agent (wild-link) that mirrors notifications to the paired
// computer, with reply, actions and dismiss in step. Only that agent may
// use it: Subscribe() checks the caller is /usr/libexec/wild-link/wild-link-agent,
// and Posted and Removed are sent to the subscriber alone, never broadcast,
// so no other process on the session bus can read what the phone shows.
//   Subscribe() -> aa{sv}   the notifications in the shade now
//   Reply(u id, s text), Invoke(u id, s action), Dismiss(u id)
//   signals Posted(a{sv}), Removed(u id)
// A notification is { id, appName, desktopEntry, summary, body, time (ms),
// actions (key, label, key, label...), canReply, silent }.
class NotificationListener : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Shell.Notifications")
public:
    explicit NotificationListener(NotificationModel *model);

public slots:
    QVariantList Subscribe();
    void Reply(uint id, const QString &text);
    void Invoke(uint id, const QString &action);
    void Dismiss(uint id);

private:
    bool allowed();
    void send(const QString &signal, const QVariant &arg);

    NotificationModel *m_model;
    QString m_subscriber;
};

class NotificationModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool doNotDisturb MEMBER m_dnd NOTIFY doNotDisturbChanged)
    // The apps behind the notifications, newest first, one entry each: the
    // status bar shows the first three and a dot for more.
    Q_PROPERTY(QStringList recentApps READ recentApps NOTIFY countChanged)
    // Those that are not silent (low urgency), for the lock screen's count
    // under "Hide silent".
    Q_PROPERTY(int alertingCount READ alertingCount NOTIFY countChanged)
public:
    enum Roles { IdRole = Qt::UserRole + 1, AppNameRole, AppIconRole, SummaryRole, BodyRole,
                 TimeRole, DesktopEntryRole, HasDefaultActionRole, GroupRole, GroupSizeRole,
                 GroupIndexRole, CanReplyRole, ReplyPlaceholderRole, GroupExpandedRole, ActionsRole,
                 SilentRole };

    explicit NotificationModel(QObject *parent = nullptr);
    bool registerOnBus();

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return m_items.size(); }
    QStringList recentApps() const;
    int alertingCount() const;

    // Notifications from one app (its desktop id), for the unread badge on
    // its icon. Re-read on countChanged.
    Q_INVOKABLE int countFor(const QString &desktopId) const;
    Q_INVOKABLE void dismiss(uint id);
    Q_INVOKABLE void dismissGroup(const QString &group);
    Q_INVOKABLE void clearAll();
    Q_INVOKABLE void activate(uint id);
    // One of the notification's own actions (from its actions list, by key);
    // the app is told and the notification goes, as with activate().
    Q_INVOKABLE void invoke(uint id, const QString &actionKey);
    Q_INVOKABLE void reply(uint id, const QString &text);
    // For a tap on the banner: whether the app takes a default action, and
    // which app (its desktop id) to open when it does not.
    Q_INVOKABLE bool hasDefaultAction(uint id) const;
    // A message in a conversation (one that takes a reply): what Bubbles
    // float.
    Q_INVOKABLE bool isConversation(uint id) const;
    Q_INVOKABLE QString appOf(uint id) const;
    // A group shows all its notifications (dragged down) or only its newest
    // on a stack (dragged up).
    Q_INVOKABLE void setGroupExpanded(const QString &group, bool expanded);
    // Out of the list for a while, then back as if it had just arrived. The
    // app is not told: to it the notification is still showing.
    Q_INVOKABLE void snooze(uint id, int minutes);
    Q_INVOKABLE void snoozeGroup(const QString &group, int minutes);

    // The power policy stops the clock that ages the times while the screen
    // is off.
    void setScreenOn(bool on);
    // After a suspend, when timers have stood still: brings back what is due.
    void wakeSnoozed();

    // Called by NotificationServer.
    uint Notify(const QString &appName, uint replacesId, const QString &appIcon,
                const QString &summary, const QString &body, const QStringList &actions,
                const QVariantMap &hints, int timeout);
    void CloseNotification(uint id);

signals:
    // A new notification that shows: Sounds plays and vibrates for it.
    void alert(const QString &app, bool suppressSound);
    void countChanged();
    void doNotDisturbChanged();
    // A new notification the banner should show (not sent in Do not disturb).
    void arrived(uint id, const QString &appName, const QString &appIcon,
                 const QString &summary, const QString &body);
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString &actionKey);
    void NotificationReplied(uint id, const QString &text);
    // In the shade, new or updated (the link agent mirrors it).
    void posted(uint id);

public:
    // For the listener: one notification as it goes on the bus, or an
    // empty map when it is not in the shade.
    QVariantMap describe(uint id) const;
    QVariantList describeAll() const;

private:
    int rowOf(uint id) const;
    int groupStart(const QString &group) const;
    int groupSize(const QString &group) const;
    void groupChanged(const QString &group);
    void remove(uint id, uint reason);
    void refreshTimes();
    void updateClock();
    void insert(const Notification &n);
    void armSnooze();
    int priorityRows() const;
    void remember(const Notification &n);
    static void trimHistory(const QString &path);
    static QString normalNumber(const QString &raw);

    NotificationServer *m_server = nullptr;

    QList<Notification> m_items;
    uint m_nextId = 1;
    bool m_dnd = false;
    QTimer m_clock;
    bool m_screenOn = true;
    QSet<QString> m_expanded;
    struct Snoozed {
        Notification n;
        QDateTime until;
    };
    QList<Snoozed> m_snoozed;
    QTimer m_snoozeTimer;
};
