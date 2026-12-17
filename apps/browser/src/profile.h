// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// From KDE Angelfish's AngelfishWebProfile (lib/angelfishwebprofile.h).
// Angelfish's profile attached the ad blocker and sent downloads and site
// notifications to KDE services. This one also carries Browser's privacy
// defaults, so every tab, private or not, starts from them: third-party
// cookies refused, a common user agent and client hints, no spell checking
// service, and permissions kept per site.

#include <QQuickWebEngineProfile>
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

class QWebEngineNotification;
class QQuickWebEngineDownloadRequest;

class BrowserProfile : public QQuickWebEngineProfile
{
    Q_OBJECT
public:
    // An empty storage name makes an off-the-record profile: nothing it
    // touches (cookies, cache, storage, history of permissions) reaches disk.
    explicit BrowserProfile(const QString &storageName, QObject *parent = nullptr);

    static QString userAgent();

private:
    void handleDownload(QQuickWebEngineDownloadRequest *download);
    void showNotification(QWebEngineNotification *notification);
};

// The two profiles QML uses: `normal` and `incognito` (private tabs).
class Profiles : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QQuickWebEngineProfile *normal READ normal CONSTANT)
    Q_PROPERTY(QQuickWebEngineProfile *incognito READ incognito CONSTANT)
    Q_PROPERTY(QString chromiumVersion READ chromiumVersion CONSTANT)
public:
    static Profiles *instance();
    static Profiles *create(QQmlEngine *, QJSEngine *) { return instance(); }
    QQuickWebEngineProfile *normal() const { return m_normal; }
    QQuickWebEngineProfile *incognito() const { return m_incognito; }
    QString chromiumVersion() const;

    // Forgets cookies, cache and site data of the normal profile.
    Q_INVOKABLE void clearBrowsingData();

private:
    explicit Profiles(QObject *parent = nullptr);
    BrowserProfile *m_normal;
    BrowserProfile *m_incognito;
};
