// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Calendar's way to the phone's calendar store. The app runs in its
// sandbox and cannot see the store; it asks the Wild OS runtime's broker
// (WILD_BROKER), which checks the calendar permission, asks the person the
// first time, and relays each request (platform level 2, D101). One more
// connection stays open for "watch": the broker writes a line whenever
// events change, so nothing here polls, and a frozen app finds the lines
// waiting when it comes back.

#include <QJSValue>
#include <QObject>
#include <QVariantMap>

class Store : public QObject
{
    Q_OBJECT
    // Goes up on every change to the events, for bindings to refresh.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    // unknown (not asked yet), allowed, denied, unavailable (no store)
    Q_PROPERTY(QString access READ access NOTIFY accessChanged)
public:
    explicit Store(QObject *parent = nullptr);
    int revision() const { return m_revision; }
    QString access() const { return m_access; }

    // method and args as in org.wildos.Pim.Apps (calendar scope); done is
    // called with the answer object.
    Q_INVOKABLE void call(const QString &method, const QVariantMap &args, const QJSValue &done = {});

    // .ics files in Downloads, newest first: path, name, when.
    Q_INVOKABLE QVariantList icsFiles() const;
    Q_INVOKABLE QString readFile(const QString &path) const;
    // Saves text as NAME.ics in Downloads; returns the path or "".
    Q_INVOKABLE QString saveToDownloads(const QString &name, const QString &text) const;

signals:
    void changed();
    void accessChanged();

private:
    void startWatch();
    void setAccess(const QString &a);

    int m_revision = 0;
    QString m_access = QStringLiteral("unknown");
    bool m_watching = false;
};
