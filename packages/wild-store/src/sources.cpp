#include "sources.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

// The runtime's errors are sentence fragments; the page shows sentences.
QString sentence(const QString &error)
{
    if (error.isEmpty()) {
        return QStringLiteral("Something went wrong.");
    }
    return error.left(1).toUpper() + error.mid(1) + (error.endsWith('.') ? "" : ".");
}

} // namespace

Sources::Sources(QObject *parent)
    : QObject(parent)
{
}

Sources::~Sources()
{
    if (m_process) {
        m_process->kill();
        m_process->waitForFinished(2000);
    }
}

void Sources::reload()
{
    // Only local files are read (the cached, checked indexes), so this is
    // quick enough to wait for.
    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.start("wild-apps", {"--json", "repo", "list"});
    p.waitForFinished(30000);
    m_list = QJsonDocument::fromJson(p.readAllStandardOutput()).array().toVariantList();
    emit listChanged();
}

QVariantMap Sources::source(const QString &name) const
{
    for (const QVariant &v : m_list) {
        if (v.toMap().value("name").toString() == name) {
            return v.toMap();
        }
    }
    return {};
}

void Sources::start(const QStringList &args, const QString &kind)
{
    if (m_process) {
        return;
    }
    m_error.clear();
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::SeparateChannels);
    connect(m_process, &QProcess::finished, this, [this, kind](int code, QProcess::ExitStatus status) {
        QString error;
        QString name;
        for (const QByteArray &line : m_process->readAllStandardOutput().split('\n')) {
            const QJsonObject o = QJsonDocument::fromJson(line).object();
            const QString event = o.value("event").toString();
            if (event == u"source") {
                m_found = o.toVariantMap();
            } else if (event == u"error") {
                error = o.value("message").toString();
            } else if (event == u"done") {
                name = o.value("name").toString();
            }
        }
        m_process->deleteLater();
        m_process = nullptr;
        const bool ok = status == QProcess::NormalExit && code == 0 && error.isEmpty();
        if (!ok) {
            m_error = sentence(error);
            if (kind == u"check") {
                m_found.clear();
            }
        }
        emit stateChanged();
        if (ok && kind == u"add") {
            reload();
            emit added(name);
        } else if (ok && kind == u"remove") {
            reload();
            emit removed(name);
        }
    });
    m_process->start("wild-apps", args);
    emit stateChanged();
}

void Sources::check(const QString &address)
{
    if (address.trimmed().isEmpty()) {
        return;
    }
    m_found.clear();
    start({"--json", "repo", "inspect", address.trimmed()}, "check");
}

void Sources::add()
{
    if (m_found.isEmpty() || m_found.value("alreadyAdded").toBool()) {
        return;
    }
    QStringList args = {"--json", "repo", "add", m_found.value("url").toString(), "--channel",
                        m_found.value("channel").toString()};
    // Pinned to the key the page showed, so one swapped in between is refused.
    for (const QVariant &k : m_found.value("keyIds").toList()) {
        args << "--fingerprint" << k.toString();
    }
    start(args, "add");
}

void Sources::remove(const QString &name)
{
    start({"--json", "repo", "remove", name}, "remove");
}

void Sources::clear()
{
    if (m_process) {
        return;
    }
    m_found.clear();
    m_error.clear();
    emit stateChanged();
}
