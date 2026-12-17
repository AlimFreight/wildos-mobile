#pragma once

#include <QObject>
#include <QVariantMap>

// The app's media session on the session bus (MPRIS 2), so the shell's
// pull-down card and lock screen show what is playing and control it, and
// so wildos-perfd keeps the app running while it plays (D57: the shell
// keeps apps whose MPRIS player is Playing).
//
// The bus name is org.mpris.MediaPlayer2.<app id>. Inside the sandbox the
// D-Bus filter must let the app own that name; see docs/platform.md,
// "Proposed for level 2". Without it, registration fails quietly and the
// app plays as before, without the card.
class Mpris : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool registered READ registered NOTIFY registeredChanged)
    Q_PROPERTY(QString status READ status WRITE setStatus NOTIFY changed)
    Q_PROPERTY(QVariantMap metadata READ metadata WRITE setMetadata NOTIFY changed)
    Q_PROPERTY(qint64 position READ position WRITE setPosition)
    Q_PROPERTY(bool canGoNext READ canGoNext WRITE setCanGoNext NOTIFY changed)
    Q_PROPERTY(bool canGoPrevious READ canGoPrevious WRITE setCanGoPrevious NOTIFY changed)
    Q_PROPERTY(bool canSeek READ canSeek WRITE setCanSeek NOTIFY changed)
public:
    explicit Mpris(const QString &appId, const QString &identity, QObject *parent = nullptr);

    bool registered() const { return m_registered; }
    QString status() const { return m_status; }
    void setStatus(const QString &s);
    QVariantMap metadata() const { return m_meta; }
    // title, artist (string), album, length (ms), artUrl (the cover's web
    // address; fetched into the cache), id (any unique string).
    void setMetadata(const QVariantMap &m);
    qint64 position() const { return m_position; }
    void setPosition(qint64 ms) { m_position = ms; }
    bool canGoNext() const { return m_canNext; }
    void setCanGoNext(bool on);
    bool canGoPrevious() const { return m_canPrevious; }
    void setCanGoPrevious(bool on);
    bool canSeek() const { return m_canSeek; }
    void setCanSeek(bool on);

    // Tell listeners the position jumped (after a seek), in milliseconds.
    Q_INVOKABLE void seeked(qint64 ms);

    QVariantMap dbusMetadata() const;
    // The path outside the sandbox of a file in the app's home.
    static QString hostPath(const QString &inside);
    QString appId() const { return m_appId; }
    QString identity() const { return m_identity; }

signals:
    void registeredChanged();
    void changed();
    void playRequested();
    void pauseRequested();
    void playPauseRequested();
    void stopRequested();
    void nextRequested();
    void previousRequested();
    void seekRequested(qint64 offsetMs);
    void setPositionRequested(qint64 ms);
    void raiseRequested();

private:
    void notify(const QVariantMap &props);
    QString m_appId;
    QString m_identity;
    bool m_registered = false;
    QString m_status = QStringLiteral("Stopped");
    QVariantMap m_meta;
    qint64 m_position = 0;
    bool m_canNext = false;
    bool m_canPrevious = false;
    bool m_canSeek = true;
};
