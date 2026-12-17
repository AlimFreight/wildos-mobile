// Requests from the paired computer that need this phone's approval (the
// phone as the desktop's security key, docs/phone-link.md): admin
// prompts, sign-in, unlock and SSH key use. The wildos-link daemon emits
// ApprovalRequested on org.wildos.Link; the shell shows the approval sheet
// over everything, the lock screen included, and answers with
// RespondApproval once the fingerprint (or the PIN) has matched. The
// daemon signs the answer with the phone's pairing key; the shell never
// holds a key or the request's nonce.
//
// Requests queue and show one at a time. Each lasts at most 60 seconds
// from when the computer asked; the sheet counts down and goes when it
// runs out. (The daemon does not yet say when the computer stops waiting,
// as when the person types the password instead; docs/phone-link.md.)
#pragma once

#include <QDBusConnection>
#include <QDateTime>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

class LinkApprovals : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool pending READ pending NOTIFY currentChanged)
    Q_PROPERTY(QString title READ title NOTIFY currentChanged)
    Q_PROPERTY(QString changes READ changes NOTIFY currentChanged)
    Q_PROPERTY(QString source READ source NOTIFY currentChanged)
    // admin, signin, unlock or ssh.
    Q_PROPERTY(QString kind READ kind NOTIFY currentChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY currentChanged)
    Q_PROPERTY(int secondsLeft READ secondsLeft NOTIFY secondsLeftChanged)
    // An answer is on its way to the daemon.
    Q_PROPERTY(bool answering READ answering NOTIFY currentChanged)
public:
    explicit LinkApprovals(QObject *parent = nullptr);

    bool pending() const { return !m_queue.isEmpty(); }
    QString title() const { return field("title"); }
    QString changes() const { return field("changes"); }
    QString source() const { return field("source"); }
    QString kind() const { return field("kind"); }
    QString deviceName() const { return m_deviceName; }
    int secondsLeft() const;
    bool answering() const { return m_answering; }

    // Called after the fingerprint or PIN matched.
    Q_INVOKABLE void approve();
    Q_INVOKABLE void deny();

signals:
    void currentChanged();
    void secondsLeftChanged();
    // The request on screen ended without an answer from here (it ran
    // out, or the computer went away).
    void ended(const QString &why);

private slots:
    void onRequested(const QString &reqId, const QVariantMap &request);

private:
    QDBusConnection bus() const;
    QString field(const char *key) const;
    void answer(const QString &decision);
    void drop(const QString &reqId, const QString &why);
    void lookUpName(const QString &device);
    void tick();

    struct Request {
        QString reqId;
        QString device;
        QVariantMap body;
        qint64 expiresAt = 0;
    };
    QList<Request> m_queue;
    QString m_deviceName;
    bool m_answering = false;
    QTimer m_clock;
};
