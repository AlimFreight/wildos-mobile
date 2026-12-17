// SPDX-License-Identifier: GPL-3.0-or-later
// Everything behind the pages: the open sessions, the history that
// suggestions come from, snippets, saved hosts, SSH keys and known hosts,
// all kept in the app's own home inside its sandbox.
#pragma once

#include "session.h"

#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QVariantList>

class App : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QList<QObject *> sessions READ sessions NOTIFY sessionsChanged)
    Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY currentChanged)
    Q_PROPERTY(Session *session READ session NOTIFY currentChanged)
    Q_PROPERTY(QString home READ home CONSTANT)
    Q_PROPERTY(QStringList shells READ shells CONSTANT)
    Q_PROPERTY(QString defaultShell READ defaultShell CONSTANT)
    Q_PROPERTY(QStringList folders READ folders CONSTANT)
    Q_PROPERTY(bool hasSsh READ hasSsh CONSTANT)
    Q_PROPERTY(bool hasKeygen READ hasKeygen CONSTANT)
    Q_PROPERTY(int historyRevision READ historyRevision NOTIFY historyChanged)
    Q_PROPERTY(QVariantList snippets READ snippets NOTIFY snippetsChanged)
    Q_PROPERTY(QVariantList hosts READ hosts NOTIFY hostsChanged)
    Q_PROPERTY(QVariantList keys READ keys NOTIFY keysChanged)
    Q_PROPERTY(bool keyBusy READ keyBusy NOTIFY keysChanged)
    Q_PROPERTY(QVariantList knownHosts READ knownHosts NOTIFY knownHostsChanged)

public:
    explicit App(QObject *parent = nullptr);
    ~App() override;

    QList<QObject *> sessions() const;
    int current() const { return m_current; }
    void setCurrent(int i);
    Session *session() const;
    QString home() const;
    QStringList shells() const;
    QString defaultShell() const;
    QStringList folders() const;
    bool hasSsh() const;
    bool hasKeygen() const;
    int historyRevision() const { return m_historyRevision; }
    QVariantList snippets() const { return m_snippets; }
    QVariantList hosts() const { return m_hosts; }
    QVariantList keys() const { return m_keys; }
    bool keyBusy() const { return m_keygen != nullptr; }
    QVariantList knownHosts() const { return m_knownHosts; }

    // A shell on the phone, in the app's own space; returns its index.
    Q_INVOKABLE int newLocal(const QString &shell, const QString &startIn);
    // sudo -i on the phone itself; -1 (with a message) while Developer
    // options > Administrator access is off.
    Q_INVOKABLE int newRoot();
    // ssh to "user@host", "host -p 2222" and the like; -1 and a message if
    // it cannot be parsed or ssh is not on the phone.
    Q_INVOKABLE int connectTo(const QString &spec, const QString &name, bool agentForwarding);
    Q_INVOKABLE void closeSession(int index);

    Q_INVOKABLE QVariantList suggestions(const QString &target, const QString &prefix, int count) const;
    Q_INVOKABLE void forgetHistory();

    Q_INVOKABLE void addSnippet(const QString &title, const QString &command);
    Q_INVOKABLE void removeSnippet(int index);

    Q_INVOKABLE bool addHost(const QString &name, const QString &spec);
    Q_INVOKABLE void removeHost(int index);
    Q_INVOKABLE int connectHost(int index, bool agentForwarding);

    Q_INVOKABLE void refreshKeys();
    Q_INVOKABLE void generateKey();
    Q_INVOKABLE void importKey(const QString &url, const QString &name);
    Q_INVOKABLE void copyPublicKey(const QString &path);
    Q_INVOKABLE void removeKey(const QString &path);
    Q_INVOKABLE void refreshKnownHosts();
    Q_INVOKABLE void forgetKnownHost(int line);

    Q_INVOKABLE void say(const QString &text) { emit message(text); }
    Q_INVOKABLE void copy(const QString &text);
    Q_INVOKABLE QString clipboard() const;
    // Vibration and keeping the screen on go through the phone's services
    // (feedbackd, the inhibit portal); where the sandbox has no way to
    // them yet, these quietly do nothing.
    Q_INVOKABLE void buzz(const QString &event);
    Q_INVOKABLE void setKeepScreenOn(bool on);

signals:
    void sessionsChanged();
    void currentChanged();
    void historyChanged();
    void snippetsChanged();
    void hostsChanged();
    void keysChanged();
    void knownHostsChanged();
    void message(const QString &text);

private:
    int add(Session *s);
    QStringList baseEnvironment(const QString &shell) const;
    QString uniqueName(const QString &base) const;
    void record(const QString &target, const QString &command);
    QString dataPath(const QString &file) const;
    void load();
    void saveHistory() const;
    void saveSnippets() const;
    void saveHosts() const;
    QString sshDir() const;
    void startAgent();

    QList<Session *> m_sessions;
    int m_current = -1;
    QJsonObject m_history;
    int m_historyRevision = 0;
    QVariantList m_snippets;
    QVariantList m_hosts;
    QVariantList m_keys;
    QVariantList m_knownHosts;
    QProcess *m_keygen = nullptr;
    QProcess *m_agent = nullptr;
    QString m_agentSocket;
    QString m_inhibit;
};
