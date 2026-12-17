#include "ytengine.h"

#include <QCryptographicHash>
#include <QDir>
#include <QJSEngine>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QThreadPool>

extern "C" {
bool yte_start(const char *storage);
char *yte_call(const char *request);
void yte_free(char *s);
}

namespace {
YtEngine *s_instance = nullptr;
}

YtEngine::YtEngine(QObject *parent)
    : QObject(parent)
{
    s_instance = this;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/engine";
    QDir().mkpath(dir);
    yte_start(QFile::encodeName(dir).constData());
}

YtEngine *YtEngine::instance()
{
    return s_instance;
}

QVariantMap YtEngine::callSync(const QVariantMap &request)
{
    const QByteArray req = QJsonDocument::fromVariant(request).toJson(QJsonDocument::Compact);
    char *raw = yte_call(req.constData());
    const QVariantMap reply = QJsonDocument::fromJson(QByteArray(raw)).toVariant().toMap();
    yte_free(raw);
    return reply;
}

void YtEngine::call(const QVariantMap &request, const QJSValue &callback)
{
    const int id = m_next++;
    m_callbacks.insert(id, callback);
    m_busy++;
    emit busyChanged();
    QThreadPool::globalInstance()->start([this, id, request] {
        const QVariantMap reply = callSync(request);
        QMetaObject::invokeMethod(this, [this, id, reply] { deliver(id, reply); }, Qt::QueuedConnection);
    });
}

void YtEngine::deliver(int id, const QVariantMap &reply)
{
    m_busy--;
    emit busyChanged();
    QJSValue cb = m_callbacks.take(id);
    if (!cb.isCallable()) {
        return;
    }
    QJSEngine *js = m_js;
    if (!js) {
        return;
    }
    const bool ok = reply.contains("ok");
    cb.call({js->toScriptValue(ok ? reply.value("ok") : QVariant()),
             QJSValue(ok ? QString() : reply.value("error").toString()),
             QJSValue(ok ? QString() : reply.value("kind").toString())});
}

QString YtEngine::sha256(const QString &text) const
{
    return QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex());
}
