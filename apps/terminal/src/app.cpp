// SPDX-License-Identifier: GPL-3.0-or-later
#include "app.h"
#include "hostshell.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusObjectPath>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUrl>

#include <algorithm>
#include <climits>

namespace {

const char *kSsh = "/usr/bin/ssh";
const char *kKeygen = "/usr/bin/ssh-keygen";
const char *kAgent = "/usr/bin/ssh-agent";
const int kHistoryCap = 400;

struct Target {
    QStringList options;
    QString destination;
    QStringList command;
    QString user;
    QString host;
    QString port;
};

// ssh's own options that take a value, so "-p 2222 host" parses as it does
// for ssh itself.
bool takesValue(QChar c)
{
    return QStringLiteral("BbcDEeFIiJLlmOoPpQRSWw").contains(c);
}

bool parseTarget(const QString &spec, Target *t)
{
    QStringList words = QProcess::splitCommand(spec.trimmed());
    if (!words.isEmpty() && words.first() == u"ssh") {
        words.removeFirst();
    }
    for (int i = 0; i < words.size(); ++i) {
        const QString &w = words[i];
        if (!t->destination.isEmpty()) {
            t->command << w;
            continue;
        }
        if (w.startsWith(QLatin1Char('-')) && w.size() >= 2) {
            t->options << w;
            const QChar opt = w.at(1);
            QString value;
            if (takesValue(opt)) {
                if (w.size() > 2) {
                    value = w.mid(2);
                } else if (i + 1 < words.size()) {
                    value = words[++i];
                    t->options << value;
                } else {
                    return false;
                }
            }
            if (opt == u'p') {
                t->port = value;
            } else if (opt == u'l') {
                t->user = value;
            }
            continue;
        }
        t->destination = w;
    }
    if (t->destination.isEmpty()) {
        return false;
    }
    QString host = t->destination;
    if (host.startsWith(u"ssh://")) {
        host = host.mid(6);
    }
    const qsizetype at = host.lastIndexOf(QLatin1Char('@'));
    if (at >= 0) {
        t->user = host.left(at);
        host = host.mid(at + 1);
    }
    t->host = host;
    return !host.isEmpty() && !host.contains(QLatin1Char(' '));
}

QString shortName(const Target &t)
{
    static const QRegularExpression ip(QStringLiteral("^[0-9.]+$|:"));
    if (ip.match(t.host).hasMatch()) {
        return t.host;
    }
    return t.host.section(QLatin1Char('.'), 0, 0);
}

QString userHost(const Target &t)
{
    return t.user.isEmpty() ? t.host : t.user + QLatin1Char('@') + t.host;
}

QJsonDocument readJson(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(f.readAll());
}

void writeJson(const QString &path, const QJsonDocument &doc)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(doc.toJson(QJsonDocument::Compact));
    }
}

QString run(const QString &program, const QStringList &args, int *code = nullptr)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.start(program, args);
    p.closeWriteChannel();
    if (!p.waitForFinished(5000)) {
        p.kill();
        p.waitForFinished(1000);
        if (code) {
            *code = -1;
        }
        return {};
    }
    if (code) {
        *code = p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    }
    return QString::fromUtf8(p.readAllStandardOutput());
}

} // namespace

App::App(QObject *parent) : QObject(parent)
{
    load();
    refreshKeys();
    refreshKnownHosts();
}

App::~App()
{
    setKeepScreenOn(false);
    for (Session *s : std::as_const(m_sessions)) {
        s->close();
    }
}

QString App::dataPath(const QString &file) const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QLatin1Char('/') + file;
}

void App::load()
{
    m_history = readJson(dataPath(QStringLiteral("history.json"))).object();
    const QJsonDocument snippets = readJson(dataPath(QStringLiteral("snippets.json")));
    if (snippets.isArray()) {
        m_snippets = snippets.array().toVariantList();
    } else {
        // A first start: a few that work inside the app's own space.
        auto s = [](const char *title, const char *cmd) {
            return QVariantMap{{"title", QString::fromUtf8(title)}, {"command", QString::fromUtf8(cmd)}};
        };
        m_snippets = {
            s("Disk use by folder", "du -h -d 1 ~ | sort -h"),
            s("Biggest files here", "find . -type f -size +20M -exec ls -lh {} + | sort -k5 -h"),
            s("Memory in use", "free -h"),
            s("Show my public key", "cat ~/.ssh/*.pub"),
        };
    }
    m_hosts = readJson(dataPath(QStringLiteral("hosts.json"))).array().toVariantList();
}

void App::saveHistory() const
{
    writeJson(dataPath(QStringLiteral("history.json")), QJsonDocument(m_history));
}

void App::saveSnippets() const
{
    writeJson(dataPath(QStringLiteral("snippets.json")), QJsonDocument(QJsonArray::fromVariantList(m_snippets)));
}

void App::saveHosts() const
{
    writeJson(dataPath(QStringLiteral("hosts.json")), QJsonDocument(QJsonArray::fromVariantList(m_hosts)));
}

QList<QObject *> App::sessions() const
{
    QList<QObject *> out;
    for (Session *s : m_sessions) {
        out << s;
    }
    return out;
}

void App::setCurrent(int i)
{
    if (i >= 0 && i < m_sessions.size() && i != m_current) {
        m_current = i;
        emit currentChanged();
    }
}

Session *App::session() const
{
    return m_current >= 0 && m_current < m_sessions.size() ? m_sessions[m_current] : nullptr;
}

QString App::home() const
{
    return QDir::homePath();
}

QStringList App::shells() const
{
    QStringList out;
    for (const char *s : {"/bin/bash", "/bin/zsh", "/usr/bin/fish", "/bin/sh"}) {
        if (QFileInfo(QString::fromLatin1(s)).isExecutable()) {
            out << QString::fromLatin1(s);
        }
    }
    return out;
}

QString App::defaultShell() const
{
    const QStringList all = shells();
    return all.isEmpty() ? QStringLiteral("/bin/sh") : all.first();
}

QStringList App::folders() const
{
    QStringList out{QStringLiteral("~")};
    for (const char *f : {"Documents", "Downloads", "Music", "Pictures", "Videos"}) {
        if (QFileInfo(home() + QLatin1Char('/') + QLatin1String(f)).isDir()) {
            out << QStringLiteral("~/") + QLatin1String(f);
        }
    }
    return out;
}

bool App::hasSsh() const
{
    return QFileInfo(QString::fromLatin1(kSsh)).isExecutable();
}

bool App::hasKeygen() const
{
    return QFileInfo(QString::fromLatin1(kKeygen)).isExecutable();
}

QString App::uniqueName(const QString &base) const
{
    QString name = base;
    for (int n = 2;; ++n) {
        const bool taken = std::any_of(m_sessions.begin(), m_sessions.end(),
                                       [&](Session *s) { return s->name() == name; });
        if (!taken) {
            return name;
        }
        name = base + QLatin1Char(' ') + QString::number(n);
    }
}

void App::startAgent()
{
    if (m_agent || !QFileInfo(QString::fromLatin1(kAgent)).isExecutable()) {
        return;
    }
    QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty() || !QFileInfo(dir).isWritable()) {
        dir = QDir::tempPath();
    }
    const QString socket = dir + QStringLiteral("/terminal-ssh-agent");
    QFile::remove(socket);
    m_agent = new QProcess(this);
    m_agent->setStandardOutputFile(QProcess::nullDevice());
    m_agent->setStandardErrorFile(QProcess::nullDevice());
    m_agent->start(QString::fromLatin1(kAgent), {QStringLiteral("-D"), QStringLiteral("-a"), socket});
    if (m_agent->waitForStarted(2000)) {
        m_agentSocket = socket;
    }
}

QStringList App::baseEnvironment(const QString &shell) const
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // What the sandbox sets for this app's own Qt is not for the programs
    // run in the terminal.
    for (const QString &k : env.keys()) {
        if (k.startsWith(u"QT_") || k.startsWith(u"QML") || k.startsWith(u"QSG_") || k == u"LD_LIBRARY_PATH") {
            env.remove(k);
        }
    }
    env.insert(QStringLiteral("TERM"), QStringLiteral("xterm-256color"));
    env.insert(QStringLiteral("COLORTERM"), QStringLiteral("truecolor"));
    env.insert(QStringLiteral("SHELL"), shell);
    env.insert(QStringLiteral("PATH"), home() + QStringLiteral("/.local/bin:/usr/local/bin:/usr/bin:/bin"));
    if (env.value(QStringLiteral("LANG")).isEmpty()) {
        env.insert(QStringLiteral("LANG"), QStringLiteral("C.UTF-8"));
    }
    if (!m_agentSocket.isEmpty()) {
        env.insert(QStringLiteral("SSH_AUTH_SOCK"), m_agentSocket);
    }
    return env.toStringList();
}

int App::add(Session *s)
{
    connect(s, &Session::command, this, [this, s](const QString &cmd) { record(s->target(), cmd); });
    m_sessions << s;
    m_current = int(m_sessions.size()) - 1;
    emit sessionsChanged();
    emit currentChanged();
    return m_current;
}

int App::newLocal(const QString &shellPath, const QString &startIn)
{
    startAgent();
    QString shell = shellPath;
    if (shell.isEmpty() || !QFileInfo(shell).isExecutable()) {
        shell = defaultShell();
    }
    QString dir = startIn;
    if (dir.isEmpty() || dir == u"~") {
        dir = home();
    } else if (dir.startsWith(u"~/")) {
        dir = home() + dir.mid(1);
    }
    if (!QFileInfo(dir).isDir()) {
        dir = home();
    }
    const QString shellName = QFileInfo(shell).fileName();
    const QString share =
        QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/../share/terminal")).absolutePath();
    Session::Launch launch;
    launch.program = shell;
    launch.cwd = dir;
    launch.env = baseEnvironment(shell);
    if (shellName == u"bash") {
        launch.args = {QStringLiteral("--rcfile"), share + QStringLiteral("/bashrc"), QStringLiteral("-i")};
    } else if (shellName == u"zsh") {
        launch.env << QStringLiteral("ZDOTDIR=") + share + QStringLiteral("/zsh");
        launch.args = {QStringLiteral("-i")};
    } else {
        // sh reads no startup file here; the prompt comes from the
        // environment, in the Session board's colours.
        launch.env << QStringLiteral("PS1=\x1b[32m") + qEnvironmentVariable("USER", QStringLiteral("wild"))
                          + QLatin1Char('@') + QSysInfo::machineHostName()
                          + QStringLiteral("\x1b[90m:\x1b[97m$PWD\x1b[90m$ \x1b[0m");
        launch.args = {QStringLiteral("-i")};
    }
    QString host = QSysInfo::machineHostName();
    if (host.isEmpty() || host == u"localhost") {
        host = QStringLiteral("phone");
    }
    return add(new Session(QStringLiteral("local"), uniqueName(host), QStringLiteral("local"), shellName, launch,
                           this));
}

int App::newRoot()
{
    if (!hostshell::allowed()) {
        say(tr("Turn on Administrator access in Settings, Developer options, to open a root shell"));
        return -1;
    }
    return add(new Session(QStringLiteral("root"), uniqueName(QStringLiteral("root")), QStringLiteral("root"),
                           QStringLiteral("sudo"), Session::Launch{}, this));
}

int App::connectTo(const QString &spec, const QString &name, bool agentForwarding)
{
    if (!hasSsh()) {
        emit message(tr("This phone has no ssh"));
        return -1;
    }
    Target t;
    if (!parseTarget(spec, &t)) {
        emit message(tr("Type a host, such as alex@example.org"));
        return -1;
    }
    startAgent();
    Session::Launch launch;
    launch.program = QString::fromLatin1(kSsh);
    launch.cwd = home();
    launch.env = baseEnvironment(qEnvironmentVariable("SHELL", QStringLiteral("/bin/sh")));
    launch.args = {QStringLiteral("-o"), QStringLiteral("ServerAliveInterval=30"), QStringLiteral("-o"),
                   QStringLiteral("AddKeysToAgent=yes")};
    // Off leaves it to ~/.ssh/config, where a host can still ask for it.
    if (agentForwarding) {
        launch.args << QStringLiteral("-A");
    }
    launch.args << t.options << t.destination << t.command;
    const QString label = name.trimmed().isEmpty() ? shortName(t) : name.trimmed();
    return add(new Session(QStringLiteral("ssh"), uniqueName(label), userHost(t), QStringLiteral("ssh"), launch,
                           this));
}

void App::closeSession(int index)
{
    if (index < 0 || index >= m_sessions.size()) {
        return;
    }
    Session *s = m_sessions.takeAt(index);
    s->close();
    s->deleteLater();
    if (m_current >= m_sessions.size() || index < m_current) {
        m_current = std::max(0, m_current - 1);
    }
    if (m_sessions.isEmpty()) {
        m_current = -1;
    }
    emit sessionsChanged();
    emit currentChanged();
}

void App::record(const QString &target, const QString &command)
{
    const QString cmd = command.trimmed();
    if (cmd.isEmpty() || cmd.size() > 500) {
        return;
    }
    QJsonObject list = m_history.value(target).toObject();
    const QJsonArray was = list.value(cmd).toArray();
    list.insert(cmd, QJsonArray{was.at(0).toInt() + 1, QDateTime::currentSecsSinceEpoch()});
    if (list.size() > kHistoryCap) {
        // The least used go first, the oldest of those before the rest.
        QString drop;
        int fewest = INT_MAX;
        qint64 oldest = LLONG_MAX;
        for (auto it = list.begin(); it != list.end(); ++it) {
            const QJsonArray v = it.value().toArray();
            const int n = v.at(0).toInt();
            const qint64 when = qint64(v.at(1).toDouble());
            if (n < fewest || (n == fewest && when < oldest)) {
                fewest = n;
                oldest = when;
                drop = it.key();
            }
        }
        list.remove(drop);
    }
    m_history.insert(target, list);
    ++m_historyRevision;
    saveHistory();
    emit historyChanged();
}

QVariantList App::suggestions(const QString &target, const QString &prefix, int count) const
{
    struct Item {
        QString cmd;
        int n;
        qint64 when;
    };
    QList<Item> items;
    const QJsonObject list = m_history.value(target).toObject();
    for (auto it = list.begin(); it != list.end(); ++it) {
        if (!prefix.isEmpty() && (!it.key().startsWith(prefix) || it.key() == prefix)) {
            continue;
        }
        const QJsonArray v = it.value().toArray();
        items.append({it.key(), v.at(0).toInt(), qint64(v.at(1).toDouble())});
    }
    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
        return a.n != b.n ? a.n > b.n : a.when > b.when;
    });
    QVariantList out;
    for (const Item &i : items.mid(0, count)) {
        out << QVariantMap{{"command", i.cmd}, {"count", i.n}};
    }
    return out;
}

void App::forgetHistory()
{
    m_history = {};
    ++m_historyRevision;
    saveHistory();
    emit historyChanged();
}

void App::addSnippet(const QString &title, const QString &command)
{
    if (command.trimmed().isEmpty()) {
        return;
    }
    m_snippets.append(QVariantMap{{"title", title.trimmed().isEmpty() ? command.trimmed() : title.trimmed()},
                                  {"command", command.trimmed()}});
    saveSnippets();
    emit snippetsChanged();
}

void App::removeSnippet(int index)
{
    if (index >= 0 && index < m_snippets.size()) {
        m_snippets.removeAt(index);
        saveSnippets();
        emit snippetsChanged();
    }
}

bool App::addHost(const QString &name, const QString &spec)
{
    Target t;
    if (!parseTarget(spec, &t)) {
        emit message(tr("Type a host, such as alex@example.org"));
        return false;
    }
    m_hosts.append(QVariantMap{{"name", name.trimmed().isEmpty() ? shortName(t) : name.trimmed()},
                               {"spec", spec.trimmed()},
                               {"last", 0}});
    saveHosts();
    emit hostsChanged();
    return true;
}

void App::removeHost(int index)
{
    if (index >= 0 && index < m_hosts.size()) {
        m_hosts.removeAt(index);
        saveHosts();
        emit hostsChanged();
    }
}

int App::connectHost(int index, bool agentForwarding)
{
    if (index < 0 || index >= m_hosts.size()) {
        return -1;
    }
    QVariantMap h = m_hosts[index].toMap();
    const int i = connectTo(h.value("spec").toString(), h.value("name").toString(), agentForwarding);
    if (i >= 0) {
        h.insert("last", QDateTime::currentMSecsSinceEpoch());
        m_hosts[index] = h;
        saveHosts();
        emit hostsChanged();
    }
    return i;
}

QString App::sshDir() const
{
    return home() + QStringLiteral("/.ssh");
}

void App::refreshKeys()
{
    m_keys.clear();
    const QDir dir(sshDir());
    static const QStringList skip = {"known_hosts", "known_hosts.old", "config", "authorized_keys", "environment"};
    for (const QFileInfo &fi : dir.entryInfoList(QDir::Files, QDir::Name)) {
        if (fi.suffix() == u"pub" || skip.contains(fi.fileName())) {
            continue;
        }
        QFile f(fi.filePath());
        if (!f.open(QIODevice::ReadOnly) || !f.read(200).contains("PRIVATE KEY")) {
            continue;
        }
        const QString pub = fi.filePath() + QStringLiteral(".pub");
        QString name = fi.fileName();
        QFile pf(pub);
        if (pf.open(QIODevice::ReadOnly)) {
            const QStringList parts = QString::fromUtf8(pf.readAll()).trimmed().split(QLatin1Char(' '));
            if (parts.size() >= 3) {
                name = parts.mid(2).join(QLatin1Char(' '));
            }
        }
        QString type;
        QString fingerprint;
        if (hasKeygen()) {
            const QString out = run(QString::fromLatin1(kKeygen),
                                    {QStringLiteral("-l"), QStringLiteral("-f"), QFile::exists(pub) ? pub : fi.filePath()})
                                    .trimmed();
            const QStringList parts = out.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (parts.size() >= 2) {
                fingerprint = parts.at(1);
                type = QString(parts.last()).remove(QLatin1Char('(')).remove(QLatin1Char(')')).toLower();
            }
        }
        QString shortPrint = fingerprint;
        const qsizetype colon = fingerprint.indexOf(QLatin1Char(':'));
        if (colon > 0 && fingerprint.size() - colon > 12) {
            const QString body = fingerprint.mid(colon + 1);
            shortPrint = fingerprint.left(colon + 1) + body.left(4) + QChar(0x2026) + body.right(4);
        }
        m_keys << QVariantMap{{"path", fi.filePath()}, {"name", name}, {"type", type}, {"fingerprint", fingerprint},
                              {"short", shortPrint}};
    }
    emit keysChanged();
}

void App::generateKey()
{
    if (m_keygen || !hasKeygen()) {
        if (!hasKeygen()) {
            emit message(tr("This phone has no ssh-keygen"));
        }
        return;
    }
    QDir().mkpath(sshDir());
    QFile::setPermissions(sshDir(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QString path = sshDir() + QStringLiteral("/id_ed25519");
    for (int n = 2; QFile::exists(path); ++n) {
        path = sshDir() + QStringLiteral("/id_ed25519_") + QString::number(n);
    }
    m_keygen = new QProcess(this);
    m_keygen->setStandardOutputFile(QProcess::nullDevice());
    connect(m_keygen, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_keygen->deleteLater();
        m_keygen = nullptr;
        refreshKeys();
        emit message(status == QProcess::NormalExit && code == 0 ? tr("New key made") : tr("Could not make a key"));
    });
    // No passphrase: the app's home is already its own, behind the sandbox
    // and the phone's disk encryption.
    m_keygen->start(QString::fromLatin1(kKeygen),
                    {QStringLiteral("-q"), QStringLiteral("-t"), QStringLiteral("ed25519"), QStringLiteral("-N"),
                     QString(), QStringLiteral("-C"), QStringLiteral("Wild OS phone"), QStringLiteral("-f"), path});
    emit keysChanged();
}

void App::importKey(const QString &url, const QString &name)
{
    const QUrl u(url);
    const QString from = u.isLocalFile() ? u.toLocalFile() : url;
    QFile f(from);
    QByteArray data;
    if (f.open(QIODevice::ReadOnly)) {
        data = f.read(64 * 1024);
    }
    if (!data.contains("PRIVATE KEY-----")) {
        emit message(tr("That file is not a private key"));
        return;
    }
    QString base = name;
    base.remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]")));
    while (base.startsWith(QLatin1Char('.'))) {
        base.remove(0, 1);
    }
    if (base.isEmpty() || base.endsWith(u".pub") || base == u"known_hosts" || base == u"config") {
        base = QStringLiteral("id_imported");
    }
    QDir().mkpath(sshDir());
    QFile::setPermissions(sshDir(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QString path = sshDir() + QLatin1Char('/') + base;
    for (int n = 2; QFile::exists(path); ++n) {
        path = sshDir() + QLatin1Char('/') + base + QLatin1Char('_') + QString::number(n);
    }
    QFile out(path);
    if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size()) {
        emit message(tr("Could not keep the key"));
        return;
    }
    out.close();
    // ssh refuses a private key others could read.
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (hasKeygen()) {
        int code = 0;
        const QString pub = run(QString::fromLatin1(kKeygen),
                                {QStringLiteral("-y"), QStringLiteral("-P"), QString(), QStringLiteral("-f"), path},
                                &code);
        if (code == 0 && !pub.isEmpty()) {
            QFile pf(path + QStringLiteral(".pub"));
            if (pf.open(QIODevice::WriteOnly)) {
                pf.write(pub.trimmed().toUtf8() + ' ' + QFileInfo(path).fileName().toUtf8() + '\n');
            }
        }
    }
    refreshKeys();
    emit message(tr("Key added"));
}

void App::copyPublicKey(const QString &path)
{
    QString pub;
    QFile pf(path + QStringLiteral(".pub"));
    if (pf.open(QIODevice::ReadOnly)) {
        pub = QString::fromUtf8(pf.readAll()).trimmed();
    } else if (hasKeygen()) {
        pub = run(QString::fromLatin1(kKeygen), {QStringLiteral("-y"), QStringLiteral("-P"), QString(),
                                                 QStringLiteral("-f"), path})
                  .trimmed();
    }
    if (pub.isEmpty()) {
        emit message(tr("This key is locked with a passphrase"));
        return;
    }
    copy(pub);
    emit message(tr("Public key copied"));
}

void App::removeKey(const QString &path)
{
    if (!path.startsWith(sshDir() + QLatin1Char('/'))) {
        return;
    }
    QFile::remove(path);
    QFile::remove(path + QStringLiteral(".pub"));
    refreshKeys();
}

void App::refreshKnownHosts()
{
    m_knownHosts.clear();
    QFile f(sshDir() + QStringLiteral("/known_hosts"));
    if (f.open(QIODevice::ReadOnly)) {
        int n = 0;
        while (!f.atEnd()) {
            const QString line = QString::fromUtf8(f.readLine()).trimmed();
            const int index = n++;
            if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
                continue;
            }
            const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (parts.size() < 2) {
                continue;
            }
            QString host = parts.at(0).section(QLatin1Char(','), 0, 0);
            if (host.startsWith(u"|1|")) {
                host = tr("A hidden host name");
            } else if (host.startsWith(QLatin1Char('['))) {
                host = host.mid(1).replace(QStringLiteral("]:"), QStringLiteral(" port "));
            }
            QString type = parts.at(1);
            type.remove(QStringLiteral("ssh-")).remove(QStringLiteral("ecdsa-sha2-"));
            m_knownHosts << QVariantMap{{"line", index}, {"host", host}, {"type", type}};
        }
    }
    emit knownHostsChanged();
}

void App::forgetKnownHost(int line)
{
    const QString path = sshDir() + QStringLiteral("/known_hosts");
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    QList<QByteArray> lines = f.readAll().split('\n');
    f.close();
    if (line < 0 || line >= lines.size()) {
        return;
    }
    lines.removeAt(line);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(lines.join('\n'));
    }
    f.close();
    refreshKnownHosts();
}

void App::copy(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}

QString App::clipboard() const
{
    return QGuiApplication::clipboard()->text();
}

void App::buzz(const QString &event)
{
    QDBusMessage m = QDBusMessage::createMethodCall(
        QStringLiteral("org.sigxcpu.Feedback"), QStringLiteral("/org/sigxcpu/Feedback"),
        QStringLiteral("org.sigxcpu.Feedback"), QStringLiteral("TriggerEvent"));
    m << QStringLiteral("org.wildos.Terminal") << event << QVariantMap() << -1;
    QDBusConnection::sessionBus().asyncCall(m, 500);
}

void App::setKeepScreenOn(bool on)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!on) {
        if (!m_inhibit.isEmpty()) {
            bus.asyncCall(QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"),
                                                         m_inhibit, QStringLiteral("org.freedesktop.portal.Request"),
                                                         QStringLiteral("Close")));
            m_inhibit.clear();
        }
        return;
    }
    if (!m_inhibit.isEmpty()) {
        return;
    }
    QDBusMessage m = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"), QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.Inhibit"), QStringLiteral("Inhibit"));
    // 8: idle, so the screen does not dim or lock while a session is open.
    m << QString() << 8u << QVariantMap{{"reason", tr("A terminal session is open")}};
    auto *watch = new QDBusPendingCallWatcher(bus.asyncCall(m), this);
    connect(watch, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (!reply.isError()) {
            m_inhibit = reply.value().path();
        }
        w->deleteLater();
    });
}
