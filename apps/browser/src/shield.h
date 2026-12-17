// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// From KDE Angelfish's AdblockUrlInterceptor (src/adblockurlinterceptor.h).
// Wild OS adds what the per-site shield needs: blocked counts per site,
// shields down for a site, HTTPS-only upgrades and the Global Privacy
// Control header, all in the one interceptor every request already passes.

#include <QHash>
#include <QMutex>
#include <QSet>
#include <QStringList>
#include <QWebEngineUrlRequestInterceptor>
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <memory>

#include <adblock.rs.h>

class Shield : public QWebEngineUrlRequestInterceptor
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    Q_PROPERTY(int ruleCount READ ruleCount NOTIFY readyChanged)
    // Goes up whenever a count or a site's shield changes, so bindings that
    // call blocked() or isUp() look again.
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    Q_PROPERTY(qint64 totalBlocked READ totalBlocked NOTIFY revisionChanged)

public:
    static Shield *instance();
    static Shield *create(QQmlEngine *, QJSEngine *) { return instance(); }
    ~Shield() override;

    void interceptRequest(QWebEngineUrlRequestInfo &info) override;

    bool ready() const { return m_adblock != nullptr; }
    int ruleCount() const { return m_adblock ? int((*m_adblock)->ruleCount()) : 0; }
    int revision() const { return m_revision; }
    qint64 totalBlocked() const { return m_total; }

    // Builds a new engine from these filter list files, off the UI thread,
    // and swaps it in when it is ready. With cacheKey set, a saved engine
    // for the same lists is restored instead of parsing them again.
    void load(const QStringList &files, const QString &cacheKey);

    // Ads and trackers blocked on the page now open on this site.
    Q_INVOKABLE int blocked(const QString &host) const { return m_blocked.value(siteOf(host)); }
    // Whether blocking is on for this site (the shield toggle).
    Q_INVOKABLE bool isUp(const QString &host) const;
    Q_INVOKABLE void setUp(const QString &host, bool up);
    // For the cookie filter, which Chromium calls on its IO thread: whether
    // third-party cookies are refused on pages from host.
    bool blocksThirdPartyCookies(const QString &host) const;
    // The request for host went to https:// because HTTPS-only is on.
    Q_INVOKABLE bool upgraded(const QString &host) const { return m_upgraded.contains(host); }
    // The person chose to continue over http:// to host's site (all its
    // subdomains, which such sites often hop between), for this session.
    Q_INVOKABLE void allowHttp(const QString &host);

    Q_INVOKABLE QStringList cosmeticFilters(const QUrl &url, const QStringList &classes, const QStringList &ids) const;
    Q_INVOKABLE QString injectedScript(const QUrl &url) const;

    // The registrable part people think of as the site (news.bbc.co.uk and
    // www.bbc.co.uk are both bbc.co.uk), for counts and the toggle.
    static QString siteOf(const QString &host);

signals:
    void readyChanged();
    void revisionChanged();

private:
    explicit Shield(QObject *parent = nullptr);
    void bump();
    static QString cachePath(const QString &key);

    std::unique_ptr<rust::Box<Adblock>> m_adblock;
    QHash<QString, int> m_blocked;
    QSet<QString> m_down;
    mutable QMutex m_downLock; // m_down is also read on Chromium's IO thread
    std::atomic<bool> m_thirdPartyCookies{true};
    QSet<QString> m_upgraded;
    QSet<QString> m_httpAllowed;
    qint64 m_total = 0;
    qint64 m_savedTotal = 0;
    int m_revision = 0;
    int m_generation = 0;
};

extern "C" {
void q_cdebug_adblock(const char *message);
}
