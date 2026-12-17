#include "notifications.h"

#include "focus.h"

#include <algorithm>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

// Closed reasons from the specification.
enum { ReasonExpired = 1, ReasonDismissed = 2, ReasonClosedByCall = 3 };

namespace {
QString historyPath();
}

NotificationModel::NotificationModel(QObject *parent)
    : QAbstractListModel(parent)
{
    // "now", "4 min ago": keep the times true while there is something to
    // show them on. With the screen off nothing is drawn, so nothing ticks;
    // turning it on brings the times up to date at once.
    m_clock.setInterval(30000);
    connect(&m_clock, &QTimer::timeout, this, &NotificationModel::refreshTimes);
    connect(this, &NotificationModel::countChanged, this, &NotificationModel::updateClock);
    // History older than a day goes when the shell starts, too.
    if (QSettings(QStringLiteral("wildos"), QStringLiteral("notifications")).value("history", false).toBool()) {
        trimHistory(historyPath());
    }
    m_snoozeTimer.setSingleShot(true);
    connect(&m_snoozeTimer, &QTimer::timeout, this, &NotificationModel::wakeSnoozed);
}

void NotificationModel::refreshTimes()
{
    if (!m_items.isEmpty()) {
        emit dataChanged(index(0), index(m_items.size() - 1), {TimeRole});
    }
}

void NotificationModel::updateClock()
{
    if (m_screenOn && !m_items.isEmpty()) {
        if (!m_clock.isActive()) {
            m_clock.start();
        }
    } else {
        m_clock.stop();
    }
}

void NotificationModel::setScreenOn(bool on)
{
    if (on == m_screenOn) {
        return;
    }
    m_screenOn = on;
    if (on) {
        refreshTimes();
    }
    updateClock();
}

NotificationServer::NotificationServer(NotificationModel *model)
    : QObject(model)
    , m_model(model)
{
    connect(model, &NotificationModel::NotificationClosed, this, &NotificationServer::NotificationClosed);
    connect(model, &NotificationModel::ActionInvoked, this, &NotificationServer::ActionInvoked);
    connect(model, &NotificationModel::NotificationReplied, this, &NotificationServer::NotificationReplied);
}

QStringList NotificationServer::GetCapabilities()
{
    return {"body", "actions", "persistence", "inline-reply"};
}

QString NotificationServer::GetServerInformation(QString &vendor, QString &version, QString &specVersion)
{
    vendor = "Wild OS";
    version = "0.1";
    specVersion = "1.2";
    return "wild-shell";
}

uint NotificationServer::Notify(const QString &appName, uint replacesId, const QString &appIcon,
                                const QString &summary, const QString &body,
                                const QStringList &actions, const QVariantMap &hints, int timeout)
{
    return m_model->Notify(appName, replacesId, appIcon, summary, body, actions, hints, timeout);
}

void NotificationServer::CloseNotification(uint id)
{
    m_model->CloseNotification(id);
}

bool NotificationModel::registerOnBus()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerService("org.freedesktop.Notifications")) {
        return false;
    }
    m_server = new NotificationServer(this);
    bus.registerObject("/org/wildos/Shell/Notifications", new NotificationListener(this), QDBusConnection::ExportAllSlots);
    return bus.registerObject("/org/freedesktop/Notifications", m_server,
                              QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
}

uint NotificationModel::Notify(const QString &appName, uint replacesId, const QString &appIcon,
                               const QString &summary, const QString &body,
                               const QStringList &actions, const QVariantMap &hints, int timeout)
{
    Q_UNUSED(timeout);
    Notification n;
    n.appName = appName;
    n.appIcon = appIcon.isEmpty() ? hints.value("image-path").toString() : appIcon;
    n.summary = summary;
    n.body = body;
    n.actions = actions;
    n.desktopEntry = hints.value("desktop-entry").toString();
    n.group = n.desktopEntry.isEmpty() ? appName : n.desktopEntry;
    n.replyPlaceholder = hints.value("x-kde-reply-placeholder-text").toString();
    n.time = QDateTime::currentDateTime();
    n.silent = hints.contains("urgency") && hints.value("urgency").toUInt() == 0;

    // Settings' Notifications page (docs/settings-keys.md, notifications.conf).
    QSettings prefs(QStringLiteral("wildos"), QStringLiteral("notifications"));
    const QString app = n.desktopEntry.isEmpty() ? appName : n.desktopEntry;
    if (prefs.value("blocked").toStringList().contains(app)) {
        // Blocked: nothing shows, nothing is kept. The app still gets an id.
        return m_nextId++;
    }
    // Paused by Focus: kept for later, without a sound or a banner.
    if (FocusMode::instance() && FocusMode::instance()->paused(app)) {
        n.silent = true;
    }
    const QString number = normalNumber(hints.value("x-wildos-number").toString().isEmpty()
                                            ? summary : hints.value("x-wildos-number").toString());
    if (n.desktopEntry == QLatin1String("org.wildos.Messages") && !number.isEmpty()) {
        for (const QString &p : prefs.value("priorityConversations").toStringList()) {
            if (normalNumber(p) == number) {
                n.priority = true;
                // Its own group, so it can sort above the rest of Messages.
                n.group = n.desktopEntry + QLatin1Char('#') + number;
                break;
            }
        }
    }
    if (prefs.value("history", false).toBool()) {
        remember(n);
    }

    // A snoozed notification the app updates stays snoozed, updated.
    for (Snoozed &s : m_snoozed) {
        if (replacesId && s.n.id == replacesId) {
            n.id = replacesId;
            n.group = s.n.group;
            s.n = n;
            return n.id;
        }
    }
    const int existing = replacesId ? rowOf(replacesId) : -1;
    if (existing >= 0) {
        n.id = replacesId;
        n.group = m_items.at(existing).group;
        m_items[existing] = n;
        emit dataChanged(index(existing), index(existing));
        // An update can change its urgency, and so alertingCount.
        emit countChanged();
    } else {
        n.id = m_nextId++;
        insert(n);
    }
    emit posted(n.id);
    const bool urgent = hints.value("urgency").toUInt() == 2;
    if (!m_dnd || urgent || n.priority) {
        emit arrived(n.id, n.appName, n.appIcon, n.summary, n.body);
        // An update to one already showing does not alert again.
        if (existing < 0) {
            emit alert(app, hints.value("suppress-sound").toBool());
        }
    }
    return n.id;
}

void NotificationModel::remove(uint id, uint reason)
{
    const int row = rowOf(id);
    if (row < 0) {
        return;
    }
    const QString group = m_items.at(row).group;
    beginRemoveRows({}, row, row);
    m_items.removeAt(row);
    endRemoveRows();
    if (groupStart(group) < 0) {
        m_expanded.remove(group);
    }
    groupChanged(group);
    emit countChanged();
    emit NotificationClosed(id, reason);
}

void NotificationModel::CloseNotification(uint id)
{
    for (int i = 0; i < m_snoozed.size(); ++i) {
        if (m_snoozed.at(i).n.id == id) {
            m_snoozed.removeAt(i);
            armSnooze();
            emit NotificationClosed(id, ReasonClosedByCall);
            return;
        }
    }
    remove(id, ReasonClosedByCall);
}

void NotificationModel::dismiss(uint id)
{
    remove(id, ReasonDismissed);
}

void NotificationModel::dismissGroup(const QString &group)
{
    QList<uint> ids;
    for (const Notification &n : std::as_const(m_items)) {
        if (n.group == group) {
            ids.append(n.id);
        }
    }
    for (uint id : ids) {
        remove(id, ReasonDismissed);
    }
}

void NotificationModel::clearAll()
{
    const auto items = m_items;
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
    for (const Notification &n : items) {
        emit NotificationClosed(n.id, ReasonDismissed);
    }
}

void NotificationModel::invoke(uint id, const QString &actionKey)
{
    const int row = rowOf(id);
    if (row < 0 || !m_items.at(row).actions.contains(actionKey)) {
        return;
    }
    emit ActionInvoked(id, actionKey);
    dismiss(id);
}

void NotificationModel::activate(uint id)
{
    const int row = rowOf(id);
    if (row < 0) {
        return;
    }
    if (m_items.at(row).actions.contains("default")) {
        emit ActionInvoked(id, "default");
    }
    dismiss(id);
}

void NotificationModel::reply(uint id, const QString &text)
{
    const int row = rowOf(id);
    if (row < 0 || text.trimmed().isEmpty()) {
        return;
    }
    emit NotificationReplied(id, text);
    dismiss(id);
}

bool NotificationModel::hasDefaultAction(uint id) const
{
    const int row = rowOf(id);
    return row >= 0 && m_items.at(row).actions.contains("default");
}

bool NotificationModel::isConversation(uint id) const
{
    const int row = rowOf(id);
    return row >= 0 && (m_items.at(row).actions.contains(QStringLiteral("inline-reply"))
                        || !m_items.at(row).replyPlaceholder.isEmpty());
}

QString NotificationModel::appOf(uint id) const
{
    const int row = rowOf(id);
    return row >= 0 ? m_items.at(row).desktopEntry : QString();
}

int NotificationModel::rowOf(uint id) const
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).id == id) {
            return i;
        }
    }
    return -1;
}

int NotificationModel::groupStart(const QString &group) const
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).group == group) {
            return i;
        }
    }
    return -1;
}

int NotificationModel::groupSize(const QString &group) const
{
    int size = 0;
    for (const Notification &n : m_items) {
        size += n.group == group;
    }
    return size;
}

void NotificationModel::groupChanged(const QString &group)
{
    const int start = groupStart(group);
    if (start >= 0) {
        emit dataChanged(index(start), index(start + groupSize(group) - 1),
                         {GroupSizeRole, GroupIndexRole});
    }
}

int NotificationModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

static QString relativeTime(const QDateTime &t)
{
    const qint64 secs = t.secsTo(QDateTime::currentDateTime());
    if (secs < 60) {
        return QStringLiteral("now");
    }
    if (secs < 3600) {
        return QStringLiteral("%1 min ago").arg(secs / 60);
    }
    return t.toString(QStringLiteral("HH:mm"));
}

QVariant NotificationModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size()) {
        return {};
    }
    const Notification &n = m_items.at(index.row());
    switch (role) {
    case IdRole: return n.id;
    case AppNameRole: return n.appName;
    case AppIconRole: return n.appIcon;
    case SummaryRole: return n.summary;
    case BodyRole: return n.body;
    case TimeRole: return relativeTime(n.time);
    case DesktopEntryRole: return n.desktopEntry;
    case HasDefaultActionRole: return n.actions.contains("default");
    case GroupRole: return n.group;
    case GroupSizeRole: return groupSize(n.group);
    case GroupIndexRole: return index.row() - groupStart(n.group);
    case CanReplyRole: return n.actions.contains("inline-reply");
    case ReplyPlaceholderRole: return n.replyPlaceholder;
    case GroupExpandedRole: return m_expanded.contains(n.group);
    case SilentRole: return n.silent;
    case ActionsRole: {
        // The spec's flat [key, label, key, label...] list, as {key, label}
        // pairs; the default action and inline reply have their own places.
        QVariantList out;
        for (int i = 0; i + 1 < n.actions.size(); i += 2) {
            const QString &key = n.actions.at(i);
            if (key == QLatin1String("default") || key == QLatin1String("inline-reply") || n.actions.at(i + 1).isEmpty()) {
                continue;
            }
            out.append(QVariantMap{{"key", key}, {"label", n.actions.at(i + 1)}});
        }
        return out;
    }
    }
    return {};
}

QHash<int, QByteArray> NotificationModel::roleNames() const
{
    return {{IdRole, "notificationId"}, {AppNameRole, "appName"}, {AppIconRole, "appIcon"},
            {SummaryRole, "summary"}, {BodyRole, "body"}, {TimeRole, "time"},
            {DesktopEntryRole, "desktopEntry"}, {HasDefaultActionRole, "hasDefaultAction"},
            {GroupRole, "group"}, {GroupSizeRole, "groupSize"}, {GroupIndexRole, "groupIndex"},
            {CanReplyRole, "canReply"}, {ReplyPlaceholderRole, "replyPlaceholder"}, {GroupExpandedRole, "groupExpanded"},
            {ActionsRole, "actions"}, {SilentRole, "silent"}};
}

// The newest notification heads its app's group, and that group moves to
// the top of the shade.
void NotificationModel::insert(const Notification &n)
{
    // Priority conversations stay above everything else.
    const int top = n.priority ? 0 : priorityRows();
    const int start = groupStart(n.group);
    const int at = start < 0 ? top : start;
    beginInsertRows({}, at, at);
    m_items.insert(at, n);
    endInsertRows();
    if (at > top) {
        const int size = groupSize(n.group);
        beginMoveRows({}, at, at + size - 1, {}, top);
        for (int i = 0; i < size; ++i) {
            m_items.move(at + i, top + i);
        }
        endMoveRows();
    }
    groupChanged(n.group);
    emit countChanged();
}

void NotificationModel::setGroupExpanded(const QString &group, bool expanded)
{
    if (expanded == m_expanded.contains(group)) {
        return;
    }
    if (expanded) {
        m_expanded.insert(group);
    } else {
        m_expanded.remove(group);
    }
    const int start = groupStart(group);
    if (start >= 0) {
        emit dataChanged(index(start), index(start + groupSize(group) - 1), {GroupExpandedRole});
    }
}

void NotificationModel::snooze(uint id, int minutes)
{
    const int row = rowOf(id);
    if (row < 0 || minutes <= 0) {
        return;
    }
    const Notification n = m_items.at(row);
    beginRemoveRows({}, row, row);
    m_items.removeAt(row);
    endRemoveRows();
    if (groupStart(n.group) < 0) {
        m_expanded.remove(n.group);
    }
    groupChanged(n.group);
    emit countChanged();
    m_snoozed.append({n, QDateTime::currentDateTime().addSecs(qint64(minutes) * 60)});
    armSnooze();
}

void NotificationModel::snoozeGroup(const QString &group, int minutes)
{
    QList<uint> ids;
    for (const Notification &n : std::as_const(m_items)) {
        if (n.group == group) {
            ids.append(n.id);
        }
    }
    for (uint id : ids) {
        snooze(id, minutes);
    }
}

// A timer for the soonest; QTimer counts monotonic time, which stands still
// in suspend, so Power's resume calls wakeSnoozed() as well.
void NotificationModel::armSnooze()
{
    if (m_snoozed.isEmpty()) {
        m_snoozeTimer.stop();
        return;
    }
    QDateTime soonest = m_snoozed.first().until;
    for (const Snoozed &s : std::as_const(m_snoozed)) {
        soonest = qMin(soonest, s.until);
    }
    m_snoozeTimer.start(int(qBound(qint64(0), QDateTime::currentDateTime().msecsTo(soonest), qint64(24) * 3600 * 1000)));
}

void NotificationModel::wakeSnoozed()
{
    const QDateTime now = QDateTime::currentDateTime();
    QList<Notification> due;
    for (int i = m_snoozed.size() - 1; i >= 0; --i) {
        if (m_snoozed.at(i).until <= now) {
            due.prepend(m_snoozed.takeAt(i).n);
        }
    }
    for (Notification n : std::as_const(due)) {
        n.time = now;
        insert(n);
        if (!m_dnd) {
            emit arrived(n.id, n.appName, n.appIcon, n.summary, n.body);
        }
    }
    armSnooze();
}

namespace {

QString historyPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/wildos/notifications/history.jsonl");
}

} // namespace

// Numbers compare without spaces, dashes or brackets, as messages.db keeps
// them and as people type them.
QString NotificationModel::normalNumber(const QString &raw)
{
    QString out;
    for (const QChar c : raw) {
        if (c.isDigit() || (c == QLatin1Char('+') && out.isEmpty())) {
            out += c;
        }
    }
    return out.size() >= 3 ? out : QString();
}

int NotificationModel::priorityRows() const
{
    int rows = 0;
    while (rows < m_items.size() && m_items.at(rows).priority) {
        ++rows;
    }
    return rows;
}

// Notification history (Settings > Notifications): one JSON line per
// notification, kept for 24 hours, readable only by the user.
void NotificationModel::remember(const Notification &n)
{
    const QString path = historyPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    trimHistory(path);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Append)) {
        return;
    }
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    const QJsonObject line{
        {"time", n.time.toUTC().toString(Qt::ISODate)},
        {"app", n.desktopEntry.isEmpty() ? n.appName : n.desktopEntry},
        {"appName", n.appName},
        {"summary", n.summary},
        {"body", n.body},
    };
    f.write(QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n');
}

void NotificationModel::trimHistory(const QString &path)
{
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) {
        return;
    }
    const QDateTime cutoff = QDateTime::currentDateTimeUtc().addSecs(-24 * 3600);
    QByteArray kept;
    bool dropped = false;
    while (!in.atEnd()) {
        const QByteArray line = in.readLine();
        const QDateTime t = QDateTime::fromString(QJsonDocument::fromJson(line).object().value("time").toString(),
                                                  Qt::ISODate);
        if (t.isValid() && t < cutoff) {
            dropped = true;
            continue;
        }
        kept += line.endsWith('\n') ? line : line + '\n';
    }
    in.close();
    if (!dropped) {
        return;
    }
    QSaveFile out(path);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(kept);
        out.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        out.commit();
    }
}

int NotificationModel::countFor(const QString &desktopId) const
{
    if (desktopId.isEmpty()) {
        return 0;
    }
    return int(std::count_if(m_items.cbegin(), m_items.cend(), [&](const Notification &n) {
        return n.desktopEntry == desktopId;
    }));
}

int NotificationModel::alertingCount() const
{
    return int(std::count_if(m_items.cbegin(), m_items.cend(), [](const Notification &n) { return !n.silent; }));
}

QStringList NotificationModel::recentApps() const
{
    QList<Notification> items = m_items;
    std::sort(items.begin(), items.end(), [](const Notification &a, const Notification &b) {
        return a.time > b.time;
    });
    QStringList out;
    for (const Notification &n : items) {
        const QString app = n.desktopEntry.isEmpty() ? n.appName : n.desktopEntry;
        if (!app.isEmpty() && !out.contains(app)) {
            out.append(app);
        }
    }
    return out;
}

QVariantMap NotificationModel::describe(uint id) const
{
    const int row = rowOf(id);
    if (row < 0) {
        return {};
    }
    const Notification &n = m_items.at(row);
    return {{"id", n.id}, {"appName", n.appName}, {"desktopEntry", n.desktopEntry}, {"summary", n.summary},
            {"body", n.body}, {"time", n.time.toMSecsSinceEpoch()}, {"actions", n.actions},
            {"canReply", n.actions.contains(QStringLiteral("inline-reply"))}, {"silent", n.silent}};
}

QVariantList NotificationModel::describeAll() const
{
    QVariantList out;
    for (const Notification &n : m_items) {
        out.append(describe(n.id));
    }
    return out;
}

NotificationListener::NotificationListener(NotificationModel *model)
    : QObject(model)
    , m_model(model)
{
    connect(model, &NotificationModel::posted, this, [this](uint id) {
        const QVariantMap n = m_model->describe(id);
        if (!n.isEmpty()) {
            send(QStringLiteral("Posted"), n);
        }
    });
    connect(model, &NotificationModel::NotificationClosed, this,
            [this](uint id, uint) { send(QStringLiteral("Removed"), QVariant::fromValue(id)); });
}

bool NotificationListener::allowed()
{
    const QString caller = message().service();
    if (!m_subscriber.isEmpty() && caller == m_subscriber) {
        return true;
    }
    const QDBusReply<uint> pid = connection().interface()->servicePid(caller);
    const QString exe = pid.isValid() ? QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid.value())).symLinkTarget() : QString();
    if (exe != QLatin1String("/usr/libexec/wild-link/wild-link-agent")) {
        sendErrorReply(QDBusError::AccessDenied, QStringLiteral("Only the phone link agent may read notifications"));
        return false;
    }
    return true;
}

void NotificationListener::send(const QString &signal, const QVariant &arg)
{
    if (m_subscriber.isEmpty()) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createTargetedSignal(m_subscriber, QStringLiteral("/org/wildos/Shell/Notifications"),
                                                          QStringLiteral("org.wildos.Shell.Notifications"), signal);
    msg << arg;
    if (!QDBusConnection::sessionBus().send(msg)) {
        m_subscriber.clear();
    }
}

QVariantList NotificationListener::Subscribe()
{
    if (!allowed()) {
        return {};
    }
    m_subscriber = message().service();
    return m_model->describeAll();
}

void NotificationListener::Reply(uint id, const QString &text)
{
    if (allowed()) {
        m_model->reply(id, text);
    }
}

void NotificationListener::Invoke(uint id, const QString &action)
{
    if (allowed()) {
        m_model->invoke(id, action);
    }
}

void NotificationListener::Dismiss(uint id)
{
    if (allowed()) {
        m_model->dismiss(id);
    }
}
