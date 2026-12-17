// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "web.h"

#include "settings.h"
#include "shield.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QHostAddress>
#include <QLocale>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>

QUrl Web::s_initialUrl;

QString Web::privacyScript() const
{
    QFile f(QStringLiteral(":/privacy.js"));
    f.open(QIODevice::ReadOnly);
    // One seed per run of the app: a site sees the same noise all session,
    // a new one next time.
    static const quint32 seed = QRandomGenerator::system()->generate();
    return QString::fromUtf8(f.readAll()).replace(QStringLiteral("__SEED__"), QString::number(seed));
}

QString Web::fromInput(const QString &input) const
{
    const QString text = input.trimmed();
    if (text.isEmpty()) {
        return {};
    }
    // A scheme the person typed is taken at their word.
    static const QRegularExpression scheme(QStringLiteral("^(https?|file|about|data|view-source):"),
                                           QRegularExpression::CaseInsensitiveOption);
    if (scheme.match(text).hasMatch()) {
        return QUrl::fromUserInput(text).toString();
    }
    // No spaces and a dot in the host part (or localhost, or an address):
    // an address. Anything else is a search.
    const QString hostPart = text.section(u'/', 0, 0).section(u':', 0, 0);
    QHostAddress addr;
    const bool looksLikeHost = !text.contains(u' ')
        && ((hostPart.contains(u'.') && !hostPart.startsWith(u'.') && !hostPart.endsWith(u'.')
             && hostPart.section(u'.', -1).size() >= 2)
            || hostPart == u"localhost" || addr.setAddress(hostPart));
    if (looksLikeHost) {
        // https:// first; HTTPS-only falls back with a warning if it fails.
        const QUrl u = QUrl::fromUserInput(QStringLiteral("https://") + text);
        if (u.isValid()) {
            return u.toString();
        }
    }
    return BrowserSettings::instance()->searchUrl(text);
}

QString Web::displayHost(const QUrl &url) const
{
    if (url.isEmpty() || url.scheme() == u"about") {
        return {};
    }
    QString h = url.host();
    if (h.startsWith(u"www.")) {
        h.remove(0, 4);
    }
    return h.isEmpty() ? url.toString() : h;
}

QString Web::site(const QUrl &url) const
{
    return Shield::siteOf(url.host());
}

void Web::copy(const QString &text) const
{
    QGuiApplication::clipboard()->setText(text);
}

QString Web::formatSize(qint64 bytes) const
{
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeSIFormat);
}

QVariantList Web::uploadableFiles() const
{
    QVariantList out;
    const QDir dir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    for (const QFileInfo &fi : dir.entryInfoList(QDir::Files | QDir::Readable, QDir::Time)) {
        out << QVariantMap{{"name", fi.fileName()},
                           {"path", fi.absoluteFilePath()},
                           {"size", formatSize(fi.size())},
                           {"image", QStringList{"jpg", "jpeg", "png", "webp", "gif"}.contains(fi.suffix().toLower())}};
    }
    return out;
}

QStringList Web::measureUrls() const
{
    return qEnvironmentVariable("WILD_BROWSER_MEASURE").split(u' ', Qt::SkipEmptyParts);
}

void Web::measure(const QString &what) const
{
    const qint64 t0 = qEnvironmentVariable("WILD_BROWSER_T0").toLongLong();
    if (t0 > 0) {
        fprintf(stderr, "measure: %s %lld\n", qPrintable(what), QDateTime::currentMSecsSinceEpoch() - t0);
    }
}
