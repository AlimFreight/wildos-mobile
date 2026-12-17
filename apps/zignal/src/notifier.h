#pragma once

#include <QHash>
#include <QObject>
#include <QVariantMap>

// New messages as shell notifications, with a reply field in the
// notification (the shell's "inline-reply" action). Nothing is shown for the
// conversation already on screen.
class Notifier : public QObject
{
    Q_OBJECT
public:
    explicit Notifier(QObject *parent = nullptr);

private slots:
    void onClosed(uint id, uint reason);
    void onAction(uint id, const QString &action);
    void onReplied(uint id, const QString &text);

private:
    void onMessage(const QVariantMap &m);
    void withdraw(const QString &thread);

    QHash<QString, uint> m_byThread;
    QHash<uint, QString> m_threadById;
    QHash<QString, QString> m_titles;
};
