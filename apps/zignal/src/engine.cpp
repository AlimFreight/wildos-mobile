#include "engine.h"

#include <QDir>
#include <QFile>
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTimer>

extern "C" {
typedef void (*zg_event_cb)(void *ctx, const char *json);
Engine *zg_engine_start(const char *data_dir, const char *key, bool staging, zg_event_cb cb, void *ctx);
void zg_engine_command(Engine *engine, const char *json);
void zg_engine_stop(Engine *engine);
}

namespace {

SignalEngine *s_instance = nullptr;

QString dataDir()
{
    // Inside the sandbox ~ is the app's own data directory.
    return QDir::home().filePath(QStringLiteral("signal"));
}

// The SQLCipher passphrase: 32 random bytes made on first start, readable
// only by this app (its home is bound over ~ in the sandbox, owner-only
// mode). At rest it sits under the phone's full-disk encryption, which only
// the person's PIN unlocks. Level 1 has no keystore that ties a key to the
// lock screen while the phone runs; docs/platform.md proposes one.
QByteArray databaseKey()
{
    QDir().mkpath(dataDir());
    QFile f(QDir(dataDir()).filePath(QStringLiteral("key")));
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray k = f.readAll().trimmed();
        if (k.size() == 64) {
            return k;
        }
    }
    QByteArray raw(32, Qt::Uninitialized);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(raw.data()), raw.size() / 4);
    const QByteArray k = raw.toHex();
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        f.write(k);
    }
    return k;
}

} // namespace

SignalEngine::SignalEngine(QObject *parent) : QObject(parent)
{
    s_instance = this;
    m_staging = qEnvironmentVariable("ZIGNAL_SERVERS") == u"staging";
}

SignalEngine::~SignalEngine()
{
    stop();
    if (s_instance == this) {
        s_instance = nullptr;
    }
}

SignalEngine *SignalEngine::instance()
{
    return s_instance;
}

void SignalEngine::start()
{
    if (m_engine) {
        return;
    }
    const QByteArray dir = dataDir().toUtf8();
    const QByteArray key = databaseKey();
    m_engine = zg_engine_start(dir.constData(), key.constData(), m_staging, &SignalEngine::onEvent, this);
}

void SignalEngine::stop()
{
    if (m_engine) {
        zg_engine_stop(m_engine);
        m_engine = nullptr;
    }
}

// Called on the engine's thread; hop to ours before touching anything.
void SignalEngine::onEvent(void *ctx, const char *json)
{
    auto *self = static_cast<SignalEngine *>(ctx);
    const QVariantMap event = QJsonDocument::fromJson(QByteArray(json)).object().toVariantMap();
    QMetaObject::invokeMethod(self, [self, event] { self->handle(event); }, Qt::QueuedConnection);
}

void SignalEngine::setState(const QString &s)
{
    if (m_state != s) {
        m_state = s;
        emit stateChanged();
    }
}

void SignalEngine::handle(const QVariantMap &e)
{
    const QString type = e.value("type").toString();
    if (type == u"reply") {
        const int req = e.value("req").toInt();
        if (auto done = m_pending.take(req)) {
            done(e);
        }
    } else if (type == u"setup-needed") {
        m_linkUrl.clear();
        setState("setup");
    } else if (type == u"link-url") {
        m_linkUrl = e.value("url").toString();
        setState("linking");
        emit stateChanged();
    } else if (type == u"code-needed") {
        setState("code");
    } else if (type == u"ready") {
        m_account = e.value("account").toString();
        m_primary = e.value("primary").toBool();
        m_linkUrl.clear();
        setState("ready");
        emit stateChanged();
    } else if (type == u"queue-empty") {
        if (!m_synced) {
            m_synced = true;
            emit stateChanged();
        }
        emit queueEmpty();
        emit threadsChanged();
    } else if (type == u"message") {
        emit message(e);
    } else if (type == u"amended") {
        emit amended(e);
    } else if (type == u"typing") {
        emit typing(e.value("thread").toString(), e.value("id").toMap().value("sender").toString(),
                    e.value("started").toBool());
    } else if (type == u"expired") {
        emit expired(e.value("messages").toList());
    } else if (type == u"next-expiry") {
        // One timer for the next message due to disappear, instead of polling.
        const QVariant at = e.value("at");
        if (!at.isNull()) {
            const qint64 wait = qMax<qint64>(1000, at.toLongLong() - QDateTime::currentMSecsSinceEpoch());
            QTimer::singleShot(std::chrono::milliseconds(qMin<qint64>(wait, 24LL * 3600 * 1000)), this,
                               [this] { call(QVariantMap{{"op", "expire"}}); });
        }
    } else if (type == u"threads-changed") {
        emit threadsChanged();
    } else if (type == u"error") {
        m_lastError = e;
        emit errorChanged();
        // A refused registration or link sends the person back to the start.
        if (m_state != u"ready") {
            setState("setup");
        }
    }
}

void SignalEngine::call(const QVariantMap &cmd, std::function<void(const QVariantMap &)> done)
{
    if (!m_engine) {
        return;
    }
    QVariantMap c = cmd;
    if (done) {
        const int req = m_nextReq++;
        c.insert("req", req);
        m_pending.insert(req, std::move(done));
    }
    const QByteArray json = QJsonDocument(QJsonObject::fromVariantMap(c)).toJson(QJsonDocument::Compact);
    zg_engine_command(m_engine, json.constData());
}

void SignalEngine::command(const QVariantMap &cmd, const QJSValue &done)
{
    if (done.isCallable()) {
        QJSValue cb = done;
        call(cmd, [this, cb](const QVariantMap &reply) mutable {
            QJSEngine *js = qjsEngine(this);
            cb.call({js ? js->toScriptValue(reply) : QJSValue()});
        });
    } else {
        call(cmd);
    }
}

QString SignalEngine::scratchPath(const QString &name) const
{
    const QString base = qEnvironmentVariable("XDG_RUNTIME_DIR", QDir::tempPath()) + QStringLiteral("/zignal");
    QDir().mkpath(base);
    QString safe = name;
    safe.replace('/', '_');
    return base + '/' + safe;
}

void SignalEngine::clearError()
{
    m_lastError.clear();
    emit errorChanged();
}

void SignalEngine::restart()
{
    stop();
    m_pending.clear();
    m_linkUrl.clear();
    setState("starting");
    start();
}
