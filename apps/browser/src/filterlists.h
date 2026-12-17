// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Replaces Angelfish's AdblockFilterListsManager. Angelfish fetches each
// list straight from its publisher. Browser fetches EasyList and EasyPrivacy
// only from the Wild OS filter channel: a signed index naming each list's
// SHA-256, checked against the key built into the app, never Brave's or
// anyone else's servers. Until the first update the lists in the bundle are
// used; the bundle's own signature covers those.

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

class FilterLists : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool updatable READ updatable CONSTANT)
    // When the lists in use were published, and when the channel was last asked.
    Q_PROPERTY(QDateTime published READ published NOTIFY changed)
    Q_PROPERTY(QDateTime lastChecked READ lastChecked NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QStringList names READ names NOTIFY changed)

public:
    static FilterLists *instance();
    static FilterLists *create(QQmlEngine *, QJSEngine *) { return instance(); }

    // Loads whichever lists are newest (bundled or downloaded) into the
    // shield, and asks the channel for newer ones if a week has passed.
    void start();

    bool busy() const { return m_busy; }
    bool updatable() const;
    QDateTime published() const { return m_published; }
    QDateTime lastChecked() const;
    QString status() const { return m_status; }
    QStringList names() const { return m_names; }

    Q_INVOKABLE void update();

signals:
    void changed();

private:
    explicit FilterLists(QObject *parent = nullptr);
    struct Index {
        QDateTime generated;
        QList<QVariantMap> lists;
    };
    static bool parseIndex(const QByteArray &json, Index *out);
    static QString bundledDir();
    static QString downloadedDir();
    void loadFrom(const QString &dir, const Index &index);
    void finish(const QString &status);
    void fetchList(const QString &stage, const Index &index, int i);

    QNetworkAccessManager m_net;
    bool m_busy = false;
    QDateTime m_published;
    QString m_status;
    QStringList m_names;
};
