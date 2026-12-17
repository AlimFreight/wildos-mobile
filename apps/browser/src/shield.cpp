// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "shield.h"

#include "settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QLoggingCategory>
#include <QPointer>
#include <QStandardPaths>
#include <QThread>
#include <QWebEngineUrlRequestInfo>

Q_LOGGING_CATEGORY(AdblockCategory, "wild.browser.adblock", QtWarningMsg)
// One line per blocked request, for measuring (QT_LOGGING_RULES=wild.browser.shield.debug=true).
Q_LOGGING_CATEGORY(ShieldCategory, "wild.browser.shield", QtWarningMsg)

namespace {

// Strings from adblock-rust's request.rs, as in Angelfish.
const char *resourceType(QWebEngineUrlRequestInfo::ResourceType type)
{
    using Type = QWebEngineUrlRequestInfo::ResourceType;
    switch (type) {
    case Type::ResourceTypeMainFrame: return "main_frame";
    case Type::ResourceTypeSubFrame: return "sub_frame";
    case Type::ResourceTypeStylesheet: return "stylesheet";
    case Type::ResourceTypeScript: return "script";
    case Type::ResourceTypeFontResource: return "font";
    case Type::ResourceTypeImage: return "image";
    case Type::ResourceTypeSubResource: return "object_subrequest";
    case Type::ResourceTypeObject: return "object";
    case Type::ResourceTypeMedia: return "media";
    case Type::ResourceTypeFavicon: return "image";
    case Type::ResourceTypeXhr: return "xhr";
    case Type::ResourceTypePing: return "ping";
    case Type::ResourceTypeCspReport: return "csp_report";
    case Type::ResourceTypeWebSocket: return "websocket";
    default: return "other";
    }
}

// Names that only mean something on this network, where https:// would
// never work: the phone itself, single-label names, .local, private and
// link-local addresses. Chromium's own HTTPS-Upgrades leaves these alone too.
bool upgradeExempt(const QString &host)
{
    if (host.isEmpty() || !host.contains(u'.') || host.endsWith(u".local") || host.endsWith(u".onion")) {
        return true;
    }
    QHostAddress a;
    if (a.setAddress(host)) {
        return a.isLoopback() || a.isPrivateUse() || a.isLinkLocal() || a.isUniqueLocalUnicast();
    }
    return false;
}

std::vector<rust::String> toRust(const QStringList &list)
{
    std::vector<rust::String> out;
    out.reserve(list.size());
    for (const QString &s : list) {
        out.emplace_back(s.toStdString());
    }
    return out;
}

} // namespace

Shield::Shield(QObject *parent)
    : QWebEngineUrlRequestInterceptor(parent)
{
    const QStringList down = BrowserSettings::instance()->store().value("shields/down").toStringList();
    m_down = QSet<QString>(down.begin(), down.end());
    m_total = m_savedTotal = BrowserSettings::instance()->store().value("shields/total", 0).toLongLong();
    m_thirdPartyCookies = BrowserSettings::instance()->blockThirdPartyCookies();
    connect(BrowserSettings::instance(), &BrowserSettings::changed, this, [this] {
        m_thirdPartyCookies = BrowserSettings::instance()->blockThirdPartyCookies();
        bump();
    });
}

bool Shield::blocksThirdPartyCookies(const QString &host) const
{
    if (!m_thirdPartyCookies) {
        return false;
    }
    QMutexLocker lock(&m_downLock);
    return !m_down.contains(siteOf(host));
}

Shield *Shield::instance()
{
    static Shield *s = new Shield;
    return s;
}

Shield::~Shield()
{
    BrowserSettings::instance()->store().setValue("shields/total", m_total);
}

QString Shield::cachePath(const QString &key)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/adblock-") + key + QStringLiteral(".dat");
}

void Shield::load(const QStringList &files, const QString &cacheKey)
{
    const int generation = ++m_generation;
    const QString cache = cacheKey.isEmpty() ? QString() : cachePath(cacheKey);
    QPointer<Shield> self(this);
    // Parsing EasyList and EasyPrivacy takes a second or more on a phone;
    // a restored engine takes a fraction of that. Either way it is off the
    // UI thread, and pages load unfiltered for that moment only on the very
    // first start.
    QThread *t = QThread::create([self, files, cache, generation] {
        const std::vector<rust::String> v = toRust(files);
        const rust::Slice<const rust::String> rustFiles(v.data(), v.size());
        int rules = 0;
        if (!cache.isEmpty()) {
            QFile count(cache + QStringLiteral(".rules"));
            if (count.open(QIODevice::ReadOnly)) {
                rules = count.readAll().toInt();
            }
        }
        auto adb = std::make_unique<rust::Box<Adblock>>(
            !cache.isEmpty() && QFile::exists(cache) ? loadAdblock(cache.toStdString(), size_t(rules))
                                                     : newAdblock(rustFiles));
        if (!(*adb)->isValid() && !cache.isEmpty()) {
            adb = std::make_unique<rust::Box<Adblock>>(newAdblock(rustFiles));
        }
        if ((*adb)->isValid() && (*adb)->needsSave() && !cache.isEmpty()) {
            if ((*adb)->save(cache.toStdString())) {
                QFile count(cache + QStringLiteral(".rules"));
                if (count.open(QIODevice::WriteOnly)) {
                    count.write(QByteArray::number(qulonglong((*adb)->ruleCount())));
                }
            }
        }
        auto *raw = adb.release();
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, raw, generation] {
            std::unique_ptr<rust::Box<Adblock>> owned(raw);
            if (!self || generation != self->m_generation || !(*owned)->isValid()) {
                return;
            }
            self->m_adblock = std::move(owned);
            emit self->readyChanged();
        });
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start(QThread::LowPriority);
}

QString Shield::siteOf(const QString &host)
{
    const QStringList labels = host.toLower().split(u'.', Qt::SkipEmptyParts);
    if (labels.size() <= 2) {
        return labels.join(u'.');
    }
    // A short second-level label under a country code (co.uk, com.au,
    // ne.jp) is part of the suffix. Without the public suffix list this is
    // the rule that covers the common cases.
    const QString &tld = labels.last();
    const QString &second = labels.at(labels.size() - 2);
    const int keep = (tld.size() == 2 && second.size() <= 3) ? 3 : 2;
    return labels.mid(labels.size() - keep).join(u'.');
}

bool Shield::isUp(const QString &host) const
{
    QMutexLocker lock(&m_downLock);
    return !m_down.contains(siteOf(host));
}

void Shield::setUp(const QString &host, bool up)
{
    const QString site = siteOf(host);
    QStringList list;
    {
        QMutexLocker lock(&m_downLock);
        if (site.isEmpty() || up == !m_down.contains(site)) {
            return;
        }
        if (up) {
            m_down.remove(site);
        } else {
            m_down.insert(site);
        }
        list = QStringList(m_down.begin(), m_down.end());
    }
    list.sort();
    BrowserSettings::instance()->store().setValue("shields/down", list);
    bump();
}

void Shield::allowHttp(const QString &host)
{
    m_httpAllowed.insert(siteOf(host));
}

void Shield::bump()
{
    ++m_revision;
    emit revisionChanged();
}

void Shield::interceptRequest(QWebEngineUrlRequestInfo &info)
{
    const QUrl url = info.requestUrl();
    const QString firstHost = info.firstPartyUrl().host();
    const bool mainFrame = info.resourceType() == QWebEngineUrlRequestInfo::ResourceTypeMainFrame;

    // Global Privacy Control: the signal Brave sends, which some laws make
    // binding on sites.
    info.setHttpHeader("Sec-GPC", "1");

    if (url.scheme() == u"http" && BrowserSettings::instance()->httpsOnly() && !upgradeExempt(url.host())
        && !m_httpAllowed.contains(siteOf(url.host()))) {
        QUrl secure = url;
        secure.setScheme(QStringLiteral("https"));
        if (secure.port() == 80) {
            secure.setPort(-1);
        }
        if (mainFrame) {
            m_upgraded.insert(url.host());
        }
        info.redirect(secure);
        return;
    }

    if (mainFrame) {
        // A new page on this site: its count starts again.
        const QString site = siteOf(url.host());
        qCDebug(ShieldCategory) << "page" << site;
        if (m_blocked.remove(site) > 0) {
            bump();
        }
        return;
    }

    if (!m_adblock || !BrowserSettings::instance()->blockAds() || !isUp(firstHost)) {
        return;
    }

    const AdblockResult result = (*m_adblock)->shouldBlock(url.toString().toStdString(),
                                                           info.firstPartyUrl().toString().toStdString(),
                                                           resourceType(info.resourceType()),
                                                           info.requestMethod().toStdString());
    if (!result.redirect.empty()) {
        info.redirect(QUrl(QString::fromStdString(std::string(result.redirect))));
    } else if (result.matched) {
        info.block(true);
    } else if (!result.rewrittenUrl.empty()) {
        info.redirect(QUrl(QString::fromStdString(std::string(result.rewrittenUrl))));
        return;
    } else {
        return;
    }
    qCDebug(ShieldCategory) << "blocked" << siteOf(firstHost) << resourceType(info.resourceType()) << url.host();
    ++m_blocked[siteOf(firstHost)];
    ++m_total;
    if (m_total - m_savedTotal >= 100) {
        BrowserSettings::instance()->store().setValue("shields/total", m_total);
        m_savedTotal = m_total;
    }
    bump();
}

QStringList Shield::cosmeticFilters(const QUrl &url, const QStringList &classes, const QStringList &ids) const
{
    if (!m_adblock || !BrowserSettings::instance()->blockAds() || !isUp(url.host())) {
        return {};
    }
    const auto c = toRust(classes);
    const auto i = toRust(ids);
    QStringList out;
    for (const rust::String &s : (*m_adblock)->getCosmeticFilters(url.toString().toStdString(),
                                                                   {c.data(), c.size()}, {i.data(), i.size()})) {
        out << QString::fromStdString(std::string(s));
    }
    return out;
}

QString Shield::injectedScript(const QUrl &url) const
{
    if (!m_adblock || !BrowserSettings::instance()->blockAds() || !isUp(url.host())) {
        return {};
    }
    return QString::fromStdString(std::string((*m_adblock)->getInjectedScript(url.toString().toStdString())));
}

void q_cdebug_adblock(const char *message)
{
    qCDebug(AdblockCategory) << message;
}
