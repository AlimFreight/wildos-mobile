// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "profile.h"

#include "downloads.h"
#include "settings.h"
#include "shield.h"

#include <QBuffer>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QLocale>
#include <QWebEngineClientHints>
#include <QWebEngineCookieStore>
#include <QWebEngineDownloadRequest>
#include <QWebEngineNotification>
#include <QtWebEngineCore/qtwebenginecoreglobal.h>

// As in Angelfish: the QML download type is a QWebEngineDownloadRequest
// underneath, and the header that says so is private.
class QQuickWebEngineDownloadRequest : public QWebEngineDownloadRequest
{
};

namespace {

QString chromiumMajor()
{
    return QString::fromLatin1(qWebEngineChromiumVersion()).section(u'.', 0, 0);
}

} // namespace

BrowserProfile::BrowserProfile(const QString &storageName, QObject *parent)
    : QQuickWebEngineProfile(parent)
{
    if (!storageName.isEmpty()) {
        setStorageName(storageName);
        setOffTheRecord(false);
    } else {
        setOffTheRecord(true);
    }
    setUrlRequestInterceptor(Shield::instance());
    setHttpUserAgent(userAgent());
    // One language, not the list the person has set up, which is rarer.
    setHttpAcceptLanguage(QLocale().uiLanguages().value(0, QStringLiteral("en-US")));
    // Chromium's spell checking needs dictionaries downloaded from Google;
    // it stays off rather than fetching them.
    setSpellCheckEnabled(false);
    setDownloadPath(Downloads::instance()->folder());
    // Site permissions are kept for the normal profile and forgotten with a
    // private one; the profile does that itself when off the record.
    setPersistentPermissionsPolicy(PersistentPermissionsPolicy::StoreOnDisk);

    // The user agent says Chrome on Android, the most common phone browser,
    // with Chrome's frozen form (no device, no minor version). Client hints
    // must agree or they give it away, so the detailed ones carry the same
    // frozen values.
    QWebEngineClientHints *hints = clientHints();
    hints->setAllClientHintsEnabled(true);
    hints->setPlatform(QStringLiteral("Android"));
    hints->setPlatformVersion(QStringLiteral("10.0.0"));
    hints->setModel(QString());
    hints->setIsMobile(true);
    hints->setArch(QString());
    hints->setBitness(QString());
    hints->setFullVersion(chromiumMajor() + QStringLiteral(".0.0.0"));
    hints->setFullVersionList({{QStringLiteral("Chromium"), chromiumMajor() + QStringLiteral(".0.0.0")},
                               {QStringLiteral("Not-A.Brand"), QStringLiteral("99.0.0.0")}});

    // The cookie filter runs on Chromium's IO thread, so it reads only what
    // Shield guards for that.
    cookieStore()->setCookieFilter([](const QWebEngineCookieStore::FilterRequest &request) {
        return !request.thirdParty || !Shield::instance()->blocksThirdPartyCookies(request.firstPartyUrl.host());
    });

    connect(this, &QQuickWebEngineProfile::downloadRequested, this, &BrowserProfile::handleDownload);
    connect(this, &QQuickWebEngineProfile::presentNotification, this, &BrowserProfile::showNotification);
}

QString BrowserProfile::userAgent()
{
    return QStringLiteral("Mozilla/5.0 (Linux; Android 10; K) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/%1.0.0.0 "
                          "Mobile Safari/537.36")
        .arg(chromiumMajor());
}

void BrowserProfile::handleDownload(QQuickWebEngineDownloadRequest *download)
{
    Downloads::instance()->add(download);
}

// Sites only get here after the person turned notifications on for them in
// the site's shield sheet; every site starts with them off.
void BrowserProfile::showNotification(QWebEngineNotification *n)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"),
                                                    QStringLiteral("/org/freedesktop/Notifications"),
                                                    QStringLiteral("org.freedesktop.Notifications"),
                                                    QStringLiteral("Notify"));
    m << QStringLiteral("Browser") << uint(0) << QStringLiteral("org.wildos.Browser") << n->title()
      << QStringLiteral("%1\n%2").arg(n->message(), n->origin().host()) << QStringList() << QVariantMap()
      << int(-1);
    QDBusConnection::sessionBus().asyncCall(m);
    n->show();
}

Profiles::Profiles(QObject *parent)
    : QObject(parent)
    , m_normal(new BrowserProfile(QStringLiteral("default"), this))
    , m_incognito(new BrowserProfile(QString(), this))
{
}

Profiles *Profiles::instance()
{
    static Profiles *s = new Profiles;
    return s;
}

QString Profiles::chromiumVersion() const
{
    return QString::fromLatin1(qWebEngineChromiumVersion());
}

void Profiles::clearBrowsingData()
{
    m_normal->clearHttpCache();
    m_normal->cookieStore()->deleteAllCookies();
}
