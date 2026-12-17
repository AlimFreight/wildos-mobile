#pragma once

#include <QHash>
#include <QJSEngine>
#include <QJSValue>
#include <QObject>
#include <QVariant>

// The YouTube engine (apps/shared/ytengine, RustyPipe) as a QML singleton.
// Each call runs on a worker thread and answers on the GUI thread:
//
//   Engine.call({op: "search", q: "lofi"}, (ok, error, kind) => ...)
//
// `ok` is the reply's data, `error` a message and `kind` one of network,
// notfound, age, region, paid, unavailable, extraction, internal, other.
class YtEngine : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int busy READ busy NOTIFY busyChanged)
public:
    explicit YtEngine(QObject *parent = nullptr);
    static YtEngine *instance();
    void setJsEngine(QJSEngine *js) { m_js = js; }

    int busy() const { return m_busy; }

    Q_INVOKABLE void call(const QVariantMap &request, const QJSValue &callback);
    // Blocking, for C++ callers already off the GUI thread.
    QVariantMap callSync(const QVariantMap &request);

    Q_INVOKABLE QString sha256(const QString &text) const;

signals:
    void busyChanged();

private:
    void deliver(int id, const QVariantMap &reply);
    int m_next = 1;
    int m_busy = 0;
    QHash<int, QJSValue> m_callbacks;
    QJSEngine *m_js = nullptr;
};
