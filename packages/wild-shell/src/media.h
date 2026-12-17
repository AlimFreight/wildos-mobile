// What is playing, from any app that speaks MPRIS (org.mpris.MediaPlayer2).
// Feeds the media card in quick controls, and tells the power policy which
// app is playing so it keeps running with the screen off.
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QStringList>
#include <QTimer>

class Media : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString artist READ artist NOTIFY changed)
    Q_PROPERTY(QString player READ player NOTIFY changed)
    Q_PROPERTY(QString artUrl READ artUrl NOTIFY changed)
    // The player's desktop id (MPRIS DesktopEntry), empty if it gives none.
    Q_PROPERTY(QString desktopEntry READ desktopEntry NOTIFY changed)
    // Settings > Sound > Media > Resume after restart: with no player
    // running, the last thing played (kept across restarts) stays on home
    // and resume() brings it back.
    Q_PROPERTY(bool resumable READ resumable NOTIFY changed)
    Q_PROPERTY(QString lastTitle READ lastTitle NOTIFY changed)
    Q_PROPERTY(QString lastArtist READ lastArtist NOTIFY changed)
    Q_PROPERTY(QString lastEntry READ lastEntry NOTIFY changed)
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
    // Set while something on screen shows the progress (the media card).
    // The position is worked out locally from the player's rate and its
    // Seeked signal, and only ticks while this is set and the screen is on.
    Q_PROPERTY(bool showingProgress READ showingProgress WRITE setShowingProgress NOTIFY showingProgressChanged)
public:
    explicit Media(QObject *parent = nullptr);

    // A player with nothing loaded is not shown (as on Android): a store app
    // frozen in the background answers no MPRIS call, and the lock screen
    // and home showed an empty player for it.
    bool available() const { return !m_service.isEmpty() && (!m_title.isEmpty() || m_playing); }
    bool playing() const { return m_playing; }
    QString title() const { return m_title; }
    QString artist() const { return m_artist; }
    QString player() const { return m_player; }
    QString artUrl() const { return m_artUrl; }
    QString desktopEntry() const { return m_desktopEntry; }
    bool resumable() const;
    QString lastTitle() const { return m_lastTitle; }
    QString lastArtist() const { return m_lastArtist; }
    QString lastEntry() const { return m_lastEntry; }
    // Asks the next player that appears to play; the caller opens the app.
    Q_INVOKABLE void resume();
    qreal progress() const { return m_progress; }
    bool showingProgress() const { return m_showingProgress; }
    void setShowingProgress(bool on);

    // The power policy turns the ticking off with the screen.
    void setScreenOn(bool on);

    Q_INVOKABLE void playPause();
    // The pull-down's previous and next buttons (Controls board).
    Q_INVOKABLE void previous();
    Q_INVOKABLE void next();

signals:
    void changed();
    void progressChanged();
    void showingProgressChanged();

private slots:
    void nameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    void refresh();
    void seeked(qlonglong position);

private:
    void choosePlayer();
    void setService(const QString &service);
    void readPosition();
    void setPosition(qint64 pos);
    void tick();
    void updateTicking();

    QStringList m_players;
    QString m_service;
    bool m_playing = false;
    QString m_title;
    QString m_artist;
    QString m_player;
    QString m_artUrl;
    QString m_desktopEntry;
    QString m_lastTitle;
    QString m_lastArtist;
    QString m_lastEntry;
    bool m_playWhenReady = false;
    void remember();
    qint64 m_length = 0;
    qreal m_progress = 0;
    double m_rate = 1.0;
    qint64 m_position = 0; // microseconds, at m_positionAt
    QElapsedTimer m_positionAt;
    bool m_showingProgress = true;
    bool m_screenOn = true;
    QTimer m_tick;
    int m_chooseGeneration = 0;
};
