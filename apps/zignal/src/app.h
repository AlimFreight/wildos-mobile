#pragma once

#include <QObject>
#include <QSettings>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// What the app knows about itself, all from wildapp.json at build time
// (branding.h), so a rename touches one file.
class Branding : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString appName READ appName CONSTANT)
    Q_PROPERTY(QString appId READ appId CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
public:
    using QObject::QObject;
    QString appName() const;
    QString appId() const;
    QString version() const;
};

// The person's choices, kept in the app's home. Defaults follow Signal's.
class Prefs : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool readReceipts READ readReceipts WRITE setReadReceipts NOTIFY changed)
    Q_PROPERTY(bool typingIndicators READ typingIndicators WRITE setTypingIndicators NOTIFY changed)
    // Name and text in notifications, or only "New message".
    Q_PROPERTY(bool notificationContent READ notificationContent WRITE setNotificationContent NOTIFY changed)
public:
    using QObject::QObject;
    bool readReceipts() const { return m_s.value("privacy/readReceipts", true).toBool(); }
    bool typingIndicators() const { return m_s.value("privacy/typingIndicators", true).toBool(); }
    bool notificationContent() const { return m_s.value("notifications/content", true).toBool(); }
    void setReadReceipts(bool v) { m_s.setValue("privacy/readReceipts", v); emit changed(); }
    void setTypingIndicators(bool v) { m_s.setValue("privacy/typingIndicators", v); emit changed(); }
    void setNotificationContent(bool v) { m_s.setValue("notifications/content", v); emit changed(); }

signals:
    void changed();

private:
    QSettings m_s;
};

// Things QML cannot do alone: QR codes, opening links through the portal,
// the files in Pictures and Videos, and the window's place in the app's
// life (a receiver with no window, a window on top of it).
class Shell : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString openThread READ openThread NOTIFY openThreadChanged)
    Q_PROPERTY(QString visibleThread READ visibleThread WRITE setVisibleThread NOTIFY visibleThreadChanged)
    Q_PROPERTY(bool receiver READ receiver CONSTANT)
    // Something of ours is in front of the window (the file picker, the
    // microphone prompt), so leaving the screen is not leaving the app.
    Q_PROPERTY(bool busy READ busy WRITE setBusy NOTIFY busyChanged)
    // What was shared to the app: files, and text as shared.txt.
    Q_PROPERTY(QVariantList shared READ shared NOTIFY sharedChanged)
    Q_PROPERTY(QString sharedText READ sharedText NOTIFY sharedChanged)
public:
    explicit Shell(QObject *parent = nullptr);
    static Shell *instance();

    QString openThread() const { return m_openThread; }
    QString visibleThread() const { return m_visibleThread; }
    void setVisibleThread(const QString &t);
    bool receiver() const { return m_receiver; }
    void setReceiver(bool r) { m_receiver = r; }
    void requestThread(const QString &thread);
    bool busy() const { return m_busy; }
    void setBusy(bool b);
    void setShareDir(const QString &dir);
    QVariantList shared() const { return m_shared; }
    QString sharedText() const { return m_sharedText; }
    Q_INVOKABLE void clearShared();

    // Hands Signal back to the receiver: asked for when the window closes
    // or has been off the screen for a few seconds (the freezer would stop
    // it soon after). QML closes the database with releaseApp(), asks the
    // runtime for the receiver, and quits; if the receiver may not run,
    // reclaimApp() takes everything back.
    void handBack();
    Q_INVOKABLE void releaseApp();
    Q_INVOKABLE void reclaimApp();

    // An SVG data URL of `text` as a QR code, dark on light.
    Q_INVOKABLE QUrl qrCode(const QString &text) const;
    Q_INVOKABLE void openUrl(const QUrl &url) const;
    Q_INVOKABLE QString readClipboard() const;
    // Deletes a recorded voice note once it is sent; only files in ~/voice.
    Q_INVOKABLE void removeVoiceNote(const QString &path) const;
    Q_INVOKABLE QString fileUrl(const QString &path) const { return QUrl::fromLocalFile(path).toString(); }

signals:
    void openThreadChanged();
    void visibleThreadChanged();
    void raiseRequested();
    void busyChanged();
    void sharedChanged();
    void handBackRequested();

private:
    QString m_openThread;
    QString m_visibleThread;
    bool m_receiver = false;
    bool m_busy = false;
    QVariantList m_shared;
    QString m_sharedText;
    class QTimer *m_away = nullptr;
};
