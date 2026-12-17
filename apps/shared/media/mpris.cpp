#include "mpris.h"

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

namespace {

const QString kPath = QStringLiteral("/org/mpris/MediaPlayer2");

class RootAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit)
    Q_PROPERTY(bool CanRaise READ canRaise)
    Q_PROPERTY(bool HasTrackList READ hasTrackList)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ none)
    Q_PROPERTY(QStringList SupportedMimeTypes READ none)
public:
    explicit RootAdaptor(Mpris *m) : QDBusAbstractAdaptor(m), m_m(m) {}
    bool canQuit() const { return false; }
    bool canRaise() const { return true; }
    bool hasTrackList() const { return false; }
    QString identity() const { return m_m->identity(); }
    QString desktopEntry() const { return m_m->appId(); }
    QStringList none() const { return {}; }
public slots:
    void Raise() { emit m_m->raiseRequested(); }
    void Quit() {}
private:
    Mpris *m_m;
};

class PlayerAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ status)
    Q_PROPERTY(double Rate READ one)
    Q_PROPERTY(double MinimumRate READ one)
    Q_PROPERTY(double MaximumRate READ one)
    Q_PROPERTY(double Volume READ one)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(bool CanGoNext READ canNext)
    Q_PROPERTY(bool CanGoPrevious READ canPrevious)
    Q_PROPERTY(bool CanPlay READ yes)
    Q_PROPERTY(bool CanPause READ yes)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ yes)
public:
    explicit PlayerAdaptor(Mpris *m) : QDBusAbstractAdaptor(m), m_m(m) {}
    QString status() const { return m_m->status(); }
    double one() const { return 1.0; }
    QVariantMap metadata() const { return m_m->dbusMetadata(); }
    qlonglong position() const { return m_m->position() * 1000; }
    bool canNext() const { return m_m->canGoNext(); }
    bool canPrevious() const { return m_m->canGoPrevious(); }
    bool canSeek() const { return m_m->canSeek(); }
    bool yes() const { return true; }
public slots:
    void Play() { emit m_m->playRequested(); }
    void Pause() { emit m_m->pauseRequested(); }
    void PlayPause() { emit m_m->playPauseRequested(); }
    void Stop() { emit m_m->stopRequested(); }
    void Next() { emit m_m->nextRequested(); }
    void Previous() { emit m_m->previousRequested(); }
    void Seek(qlonglong offsetUs) { emit m_m->seekRequested(offsetUs / 1000); }
    void SetPosition(const QDBusObjectPath &, qlonglong us) { emit m_m->setPositionRequested(us / 1000); }
signals:
    void Seeked(qlonglong position);
private:
    Mpris *m_m;
};

} // namespace

Mpris::Mpris(const QString &appId, const QString &identity, QObject *parent)
    : QObject(parent), m_appId(appId), m_identity(identity)
{
    new RootAdaptor(this);
    new PlayerAdaptor(this);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.registerObject(kPath, this)) {
        m_registered = bus.registerService("org.mpris.MediaPlayer2." + appId);
    }
}

void Mpris::setStatus(const QString &s)
{
    if (s == m_status) {
        return;
    }
    m_status = s;
    emit changed();
    notify({{"PlaybackStatus", s}});
}

void Mpris::setMetadata(const QVariantMap &m)
{
    m_meta = m;
    emit changed();
    notify({{"Metadata", dbusMetadata()}});

    // The shell lives outside the sandbox and must not fetch from YouTube
    // itself, so a remote cover is saved in the app's cache first and
    // handed over as a file the shell can read.
    const QString remote = m.value("artUrl").toString();
    if (remote.isEmpty() || !remote.startsWith("http")) {
        return;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/art";
    QDir().mkpath(dir);
    const QString file = dir + "/" + QCryptographicHash::hash(remote.toUtf8(), QCryptographicHash::Sha1).toHex() + ".jpg";
    auto apply = [this, remote, file] {
        if (m_meta.value("artUrl").toString() != remote) {
            return;
        }
        m_meta.insert("art", hostPath(file));
        notify({{"Metadata", dbusMetadata()}});
    };
    if (QFile::exists(file)) {
        apply();
        return;
    }
    static QNetworkAccessManager *net = new QNetworkAccessManager;
    QNetworkReply *reply = net->get(QNetworkRequest(QUrl(remote)));
    connect(reply, &QNetworkReply::finished, this, [reply, file, apply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            return;
        }
        QFile f(file);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(reply->readAll());
            f.close();
            apply();
        }
    });
}

QString Mpris::hostPath(const QString &inside)
{
    // wild-apps binds ~/.local/share/wildos/app-data/ID over the home, at
    // the home's own path (docs/platform.md, "Where apps live").
    const QString id = qEnvironmentVariable("WILD_APP_ID");
    const QString home = QDir::homePath();
    if (id.isEmpty() || !inside.startsWith(home + "/")) {
        return inside;
    }
    return home + "/.local/share/wildos/app-data/" + id + inside.mid(home.size());
}

void Mpris::setCanGoNext(bool on)
{
    if (on != m_canNext) {
        m_canNext = on;
        emit changed();
        notify({{"CanGoNext", on}});
    }
}

void Mpris::setCanGoPrevious(bool on)
{
    if (on != m_canPrevious) {
        m_canPrevious = on;
        emit changed();
        notify({{"CanGoPrevious", on}});
    }
}

void Mpris::setCanSeek(bool on)
{
    if (on != m_canSeek) {
        m_canSeek = on;
        emit changed();
        notify({{"CanSeek", on}});
    }
}

void Mpris::seeked(qint64 ms)
{
    m_position = ms;
    if (!m_registered) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createSignal(kPath, "org.mpris.MediaPlayer2.Player", "Seeked");
    msg << qlonglong(ms * 1000);
    QDBusConnection::sessionBus().send(msg);
}

QVariantMap Mpris::dbusMetadata() const
{
    QVariantMap out;
    QString id = m_meta.value("id").toString();
    id.replace(QRegularExpression("[^A-Za-z0-9_]"), "_");
    out.insert("mpris:trackid", QVariant::fromValue(QDBusObjectPath("/org/wildos/track/" + (id.isEmpty() ? "none" : id))));
    if (m_meta.contains("length")) {
        out.insert("mpris:length", qlonglong(m_meta.value("length").toLongLong() * 1000));
    }
    out.insert("xesam:title", m_meta.value("title").toString());
    const QString artist = m_meta.value("artist").toString();
    if (!artist.isEmpty()) {
        out.insert("xesam:artist", QStringList{artist});
    }
    const QString album = m_meta.value("album").toString();
    if (!album.isEmpty()) {
        out.insert("xesam:album", album);
    }
    // A local file only: the shell must not fetch pictures from YouTube.
    const QString art = m_meta.value("art").toString();
    if (!art.isEmpty()) {
        out.insert("mpris:artUrl", QUrl::fromLocalFile(art).toString());
    }
    return out;
}

void Mpris::notify(const QVariantMap &props)
{
    if (!m_registered) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createSignal(kPath, "org.freedesktop.DBus.Properties", "PropertiesChanged");
    msg << QStringLiteral("org.mpris.MediaPlayer2.Player") << props << QStringList();
    QDBusConnection::sessionBus().send(msg);
}

#include "mpris.moc"
