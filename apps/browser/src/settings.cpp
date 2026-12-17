// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

#include "settings.h"

#include <QDir>
#include <QUrl>

namespace {

struct Engine {
    const char *id;
    const char *name;
    const char *note;
    const char *home;
    const char *query; // %1 is the percent-encoded terms
};

// DuckDuckGo is the default: no account, no search history kept, and its
// terms allow a browser to send searches to it. Brave Search is the other
// private choice; the rest are there because people ask for them.
const Engine kEngines[] = {
    {"duckduckgo", "DuckDuckGo", "Private, no search history", "https://duckduckgo.com/",
     "https://duckduckgo.com/?q=%1"},
    {"brave", "Brave Search", "Private, its own index", "https://search.brave.com/",
     "https://search.brave.com/search?q=%1"},
    {"startpage", "Startpage", "Private, Google results", "https://www.startpage.com/",
     "https://www.startpage.com/sp/search?query=%1"},
    {"mojeek", "Mojeek", "Private, its own index", "https://www.mojeek.com/", "https://www.mojeek.com/search?q=%1"},
    {"google", "Google", "Keeps your searches", "https://www.google.com/", "https://www.google.com/search?q=%1"},
};

const Engine &engine(const QString &id)
{
    for (const Engine &e : kEngines) {
        if (id == QLatin1String(e.id)) {
            return e;
        }
    }
    return kEngines[0];
}

} // namespace

BrowserSettings::BrowserSettings(QObject *parent)
    : QObject(parent)
    , m_settings(QDir::home().filePath(QStringLiteral(".config/browser.conf")), QSettings::IniFormat)
{
}

BrowserSettings *BrowserSettings::instance()
{
    static BrowserSettings *s = new BrowserSettings;
    return s;
}

void BrowserSettings::set(const char *key, bool on)
{
    if (value(key, !on) == on && m_settings.contains(key)) {
        return;
    }
    m_settings.setValue(key, on);
    emit changed();
}

QString BrowserSettings::searchEngine() const
{
    return QLatin1String(engine(m_settings.value("search/engine").toString()).id);
}

void BrowserSettings::setSearchEngine(const QString &id)
{
    m_settings.setValue("search/engine", QLatin1String(engine(id).id));
    emit changed();
}

QVariantList BrowserSettings::searchEngines() const
{
    QVariantList out;
    for (const Engine &e : kEngines) {
        out << QVariantMap{{"id", e.id}, {"name", e.name}, {"note", e.note}};
    }
    return out;
}

QString BrowserSettings::searchUrl(const QString &terms) const
{
    const Engine &e = engine(searchEngine());
    return QString::fromLatin1(e.query).arg(QString::fromLatin1(QUrl::toPercentEncoding(terms.trimmed())));
}

QString BrowserSettings::searchHome() const
{
    return QLatin1String(engine(searchEngine()).home);
}

QString BrowserSettings::searchName() const
{
    return QLatin1String(engine(searchEngine()).name);
}

QString BrowserSettings::sitePermission(const QString &site, const QString &what) const
{
    return m_settings.value(QStringLiteral("sites/%1/%2").arg(QString::fromLatin1(site.toUtf8().toPercentEncoding()), what))
        .toString();
}

void BrowserSettings::setSitePermission(const QString &site, const QString &what, const QString &answer)
{
    const QString key = QStringLiteral("sites/%1/%2").arg(QString::fromLatin1(site.toUtf8().toPercentEncoding()), what);
    if (answer.isEmpty()) {
        m_settings.remove(key);
    } else {
        m_settings.setValue(key, answer);
    }
    emit changed();
}
