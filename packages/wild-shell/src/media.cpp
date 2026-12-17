#include "media.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QRegularExpression>
#include <QSettings>
#include <memory>

static const char *MPRIS_PATH = "/org/mpris/MediaPlayer2";
static const char *MPRIS = "org.mpris.MediaPlayer2";
static const char *PLAYER = "org.mpris.MediaPlayer2.Player";
static const char *PROPS = "org.freedesktop.DBus.Properties";

// Every call is asynchronous: a player that is slow or hung must never stall
// the shell's UI thread, which draws every frame of every animation.
template<typename F>
static void getAll(QObject *ctx, const QString &service, const QString &iface, F done)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(service, MPRIS_PATH, PROPS, "GetAll");
    msg << iface;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 2000), ctx);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, ctx, [w, done]() {
        QDBusPendingReply<QVariantMap> r = *w;
        w->deleteLater();
        done(r.isValid() ? r.value() : QVariantMap());
    });
}

static QVariantMap toMap(const QVariant &v)
{
    QVariantMap m;
    if (v.canConvert<QDBusArgument>()) {
        v.value<QDBusArgument>() >> m;
    } else {
        m = v.toMap();
    }
    return m;
}

Media::Media(QObject *parent)
    : QObject(parent)
{
    QSettings state(QStringLiteral("wildos"), QStringLiteral("shell-state"));
    m_lastTitle = state.value("media/title").toString();
    m_lastArtist = state.value("media/artist").toString();
    m_lastEntry = state.value("media/entry").toString();
    auto bus = QDBusConnection::sessionBus();
    bus.connect("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                "NameOwnerChanged", this, SLOT(nameOwnerChanged(QString, QString, QString)));
    // The list of names, once, asynchronously; NameOwnerChanged keeps it.
    auto *w = new QDBusPendingCallWatcher(
        bus.asyncCall(QDBusMessage::createMethodCall("org.freedesktop.DBus", "/org/freedesktop/DBus",
                                                     "org.freedesktop.DBus", "ListNames")), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        QDBusPendingReply<QStringList> r = *w;
        w->deleteLater();
        for (const QString &name : r.value()) {
            if (name.startsWith("org.mpris.MediaPlayer2.") && !m_players.contains(name)) {
                m_players.append(name);
            }
        }
        choosePlayer();
    });
    // A second is the progress bar's finest step that a person can see on
    // a three-minute song; the tick reads no D-Bus, it only works it out.
    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, &Media::tick);
}

void Media::nameOwnerChanged(const QString &name, const QString &, const QString &newOwner)
{
    if (!name.startsWith("org.mpris.MediaPlayer2.")) {
        return;
    }
    m_players.removeAll(name);
    if (!newOwner.isEmpty()) {
        m_players.prepend(name);
    }
    choosePlayer();
}

// A player that is playing wins; otherwise the one that appeared last. Each
// player is asked in parallel and the choice is made once all have answered.
void Media::choosePlayer()
{
    const int generation = ++m_chooseGeneration;
    const QStringList players = m_players;
    if (players.isEmpty()) {
        setService(QString());
        return;
    }
    auto pending = std::make_shared<int>(players.size());
    auto playing = std::make_shared<QString>();
    for (const QString &name : players) {
        getAll(this, name, PLAYER, [this, name, players, pending, playing, generation](const QVariantMap &p) {
            if (generation != m_chooseGeneration) {
                return;
            }
            if (playing->isEmpty() && p.value("PlaybackStatus").toString() == "Playing") {
                *playing = name;
            }
            if (--*pending == 0) {
                setService(playing->isEmpty() ? players.value(0) : *playing);
            }
        });
    }
}

void Media::setService(const QString &service)
{
    auto bus = QDBusConnection::sessionBus();
    if (service != m_service) {
        if (!m_service.isEmpty()) {
            bus.disconnect(m_service, MPRIS_PATH, PROPS, "PropertiesChanged", this, SLOT(refresh()));
            bus.disconnect(m_service, MPRIS_PATH, PLAYER, "Seeked", this, SLOT(seeked(qlonglong)));
        }
        m_service = service;
        if (!service.isEmpty()) {
            bus.connect(service, MPRIS_PATH, PROPS, "PropertiesChanged", this, SLOT(refresh()));
            bus.connect(service, MPRIS_PATH, PLAYER, "Seeked", this, SLOT(seeked(qlonglong)));
        }
    }
    refresh();
}

void Media::refresh()
{
    if (m_service.isEmpty()) {
        m_playing = false;
        m_title.clear();
        m_artist.clear();
        m_player.clear();
        m_artUrl.clear();
        m_desktopEntry.clear();
        m_length = 0;
        m_progress = 0;
        updateTicking();
        emit changed();
        emit progressChanged();
        return;
    }
    const QString service = m_service;
    getAll(this, service, MPRIS, [this, service](const QVariantMap &p) {
        if (service != m_service) {
            return;
        }
        m_player = p.value("Identity").toString();
        m_desktopEntry = p.value("DesktopEntry").toString();
        if (m_desktopEntry.isEmpty()) {
            // Players without DesktopEntry name their bus after their app.
            m_desktopEntry = service.mid(QString("org.mpris.MediaPlayer2.").size())
                                 .remove(QRegularExpression("\\.instance[0-9_]+$"));
        }
        emit changed();
    });
    getAll(this, service, PLAYER, [this, service](const QVariantMap &p) {
        if (service != m_service) {
            return;
        }
        m_playing = p.value("PlaybackStatus").toString() == "Playing";
        const QVariantMap meta = toMap(p.value("Metadata"));
        m_title = meta.value("xesam:title").toString();
        m_artist = meta.value("xesam:artist").toStringList().join(", ");
        m_artUrl = meta.value("mpris:artUrl").toString();
        m_length = meta.value("mpris:length").toLongLong();
        m_rate = p.contains("Rate") ? p.value("Rate").toDouble() : 1.0;
        setPosition(p.value("Position").toLongLong());
        updateTicking();
        remember();
        // A resumed player plays as soon as it is there.
        if (m_playWhenReady && !m_playing) {
            m_playWhenReady = false;
            QDBusConnection::sessionBus().asyncCall(
                QDBusMessage::createMethodCall(m_service, MPRIS_PATH, PLAYER, "Play"));
        }
        emit changed();
    });
}

void Media::seeked(qlonglong position)
{
    setPosition(position);
}

// Position is the one MPRIS property players do not signal as it changes,
// so it is read when the progress starts showing and worked out from there.
void Media::readPosition()
{
    if (m_service.isEmpty()) {
        return;
    }
    const QString service = m_service;
    QDBusMessage msg = QDBusMessage::createMethodCall(service, MPRIS_PATH, PROPS, "Get");
    msg << QString(PLAYER) << QString("Position");
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, service]() {
        QDBusPendingReply<QDBusVariant> r = *w;
        w->deleteLater();
        if (service == m_service && r.isValid()) {
            setPosition(r.value().variant().toLongLong());
        }
    });
}

void Media::setPosition(qint64 pos)
{
    m_position = pos;
    m_positionAt.start();
    tick();
}

void Media::tick()
{
    qint64 pos = m_position;
    if (m_playing && m_positionAt.isValid()) {
        pos += qint64(double(m_positionAt.elapsed()) * 1000.0 * m_rate);
    }
    const qreal p = m_length > 0 ? qBound(0.0, qreal(pos) / qreal(m_length), 1.0) : 0;
    if (!qFuzzyCompare(p + 1, m_progress + 1)) {
        m_progress = p;
        emit progressChanged();
    }
}

void Media::updateTicking()
{
    const bool want = m_playing && m_length > 0 && m_showingProgress && m_screenOn;
    if (want && !m_tick.isActive()) {
        readPosition();
        m_tick.start();
    } else if (!want) {
        m_tick.stop();
    }
}

void Media::setShowingProgress(bool on)
{
    if (on == m_showingProgress) {
        return;
    }
    m_showingProgress = on;
    updateTicking();
    emit showingProgressChanged();
}

void Media::setScreenOn(bool on)
{
    m_screenOn = on;
    updateTicking();
}

void Media::playPause()
{
    if (m_service.isEmpty()) {
        return;
    }
    QDBusConnection::sessionBus().asyncCall(
        QDBusMessage::createMethodCall(m_service, MPRIS_PATH, PLAYER, "PlayPause"));
}

void Media::previous()
{
    if (!m_service.isEmpty()) {
        QDBusConnection::sessionBus().asyncCall(
            QDBusMessage::createMethodCall(m_service, MPRIS_PATH, PLAYER, "Previous"));
    }
}

void Media::next()
{
    if (!m_service.isEmpty()) {
        QDBusConnection::sessionBus().asyncCall(
            QDBusMessage::createMethodCall(m_service, MPRIS_PATH, PLAYER, "Next"));
    }
}

// The last thing played, for Resume after restart (shell state, not
// settings: it changes with every track).
void Media::remember()
{
    if (m_title.isEmpty() || m_desktopEntry.isEmpty()) {
        return;
    }
    if (m_title == m_lastTitle && m_artist == m_lastArtist && m_desktopEntry == m_lastEntry) {
        return;
    }
    m_lastTitle = m_title;
    m_lastArtist = m_artist;
    m_lastEntry = m_desktopEntry;
    QSettings state(QStringLiteral("wildos"), QStringLiteral("shell-state"));
    state.setValue("media/title", m_lastTitle);
    state.setValue("media/artist", m_lastArtist);
    state.setValue("media/entry", m_lastEntry);
}

bool Media::resumable() const
{
    if (available() || m_lastEntry.isEmpty()) {
        return false;
    }
    return QSettings(QStringLiteral("wildos"), QStringLiteral("shell")).value("media/resume", false).toBool();
}

void Media::resume()
{
    m_playWhenReady = true;
}
