// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

#include "filterlists.h"

#include "filterkey.h"
#include "settings.h"
#include "shield.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>

#include <adblock.rs.h>

namespace {

constexpr qint64 kListMax = 20 * 1024 * 1024;
constexpr int kCheckDays = 7;

QByteArray sha256(const QByteArray &data)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}

// A list file name from the index may only name a file in the same directory.
bool safeName(const QString &name)
{
    static const QRegularExpression ok(QStringLiteral("^[a-z0-9][a-z0-9._-]{0,63}$"));
    return ok.match(name).hasMatch();
}

} // namespace

FilterLists::FilterLists(QObject *parent)
    : QObject(parent)
{
    m_net.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    m_net.setTransferTimeout(30000);
}

FilterLists *FilterLists::instance()
{
    static FilterLists *s = new FilterLists;
    return s;
}

bool FilterLists::updatable() const
{
    return sizeof(kFilterKey) == 32 && kFilterChannel[0] != '\0';
}

QString FilterLists::bundledDir()
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/../share/filters");
}

QString FilterLists::downloadedDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/filters");
}

QDateTime FilterLists::lastChecked() const
{
    return BrowserSettings::instance()->store().value("filters/lastChecked").toDateTime();
}

bool FilterLists::parseIndex(const QByteArray &json, Index *out)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    if (o.value("format").toInt() != 1) {
        return false;
    }
    out->generated = QDateTime::fromString(o.value("generated").toString(), Qt::ISODate);
    out->lists.clear();
    for (const QJsonValue &v : o.value("lists").toArray()) {
        const QVariantMap m = v.toObject().toVariantMap();
        if (!safeName(m.value("file").toString()) || m.value("sha256").toString().size() != 64) {
            return false;
        }
        out->lists << m;
    }
    return out->generated.isValid() && !out->lists.isEmpty();
}

// Every file must match the index, or none of the directory is used.
void FilterLists::loadFrom(const QString &dir, const Index &index)
{
    QStringList files;
    QStringList names;
    QCryptographicHash key(QCryptographicHash::Sha256);
    for (const QVariantMap &l : index.lists) {
        const QString path = dir + u'/' + l.value("file").toString();
        files << path;
        names << l.value("name").toString();
        key.addData(l.value("sha256").toByteArray());
    }
    m_published = index.generated;
    m_names = names;
    Shield::instance()->load(files, QString::fromLatin1(key.result().toHex().left(16)));
    emit changed();
}

void FilterLists::start()
{
    Index bundled;
    Index downloaded;
    QFile b(bundledDir() + QStringLiteral("/index.json"));
    QFile d(downloadedDir() + QStringLiteral("/index.json"));
    const bool haveBundled = b.open(QIODevice::ReadOnly) && parseIndex(b.readAll(), &bundled);
    // The downloaded index was checked against its signature, and every
    // list against the index, before it was moved into place.
    const bool haveDownloaded = d.open(QIODevice::ReadOnly) && parseIndex(d.readAll(), &downloaded);
    if (haveDownloaded && (!haveBundled || downloaded.generated > bundled.generated)) {
        loadFrom(downloadedDir(), downloaded);
    } else if (haveBundled) {
        loadFrom(bundledDir(), bundled);
    }
    const QDateTime last = lastChecked();
    if (updatable() && (!last.isValid() || last.daysTo(QDateTime::currentDateTimeUtc()) >= kCheckDays)) {
        // Not during start-up, when the first page is what matters.
        QTimer::singleShot(15000, this, &FilterLists::update);
    }
}

void FilterLists::finish(const QString &status)
{
    m_busy = false;
    m_status = status;
    BrowserSettings::instance()->store().setValue("filters/lastChecked", QDateTime::currentDateTimeUtc());
    emit changed();
}

void FilterLists::update()
{
    if (m_busy || !updatable()) {
        return;
    }
    m_busy = true;
    m_status.clear();
    emit changed();
    const QUrl base(QString::fromLatin1(kFilterChannel));
    QNetworkReply *index = m_net.get(QNetworkRequest(base.resolved(QUrl(QStringLiteral("index.json")))));
    QNetworkReply *sig = m_net.get(QNetworkRequest(base.resolved(QUrl(QStringLiteral("index.json.sig")))));
    auto done = [this, index, sig] {
        if (!index->isFinished() || !sig->isFinished()) {
            return;
        }
        index->deleteLater();
        sig->deleteLater();
        if (index->error() != QNetworkReply::NoError || sig->error() != QNetworkReply::NoError) {
            finish(tr("Could not reach the Wild OS filter list service"));
            return;
        }
        const QByteArray json = index->readAll();
        const QByteArray signature = sig->readAll();
        const rust::Slice<const uint8_t> k(kFilterKey, sizeof(kFilterKey));
        const rust::Slice<const uint8_t> m(reinterpret_cast<const uint8_t *>(json.constData()), size_t(json.size()));
        const rust::Slice<const uint8_t> s(reinterpret_cast<const uint8_t *>(signature.constData()),
                                           size_t(signature.size()));
        Index fresh;
        if (!verifyEd25519(k, m, s) || !parseIndex(json, &fresh)) {
            finish(tr("The filter list update was not signed by Wild OS, so it was not used"));
            return;
        }
        // An older index, even a validly signed one, would roll the lists back.
        if (m_published.isValid() && fresh.generated <= m_published) {
            finish(tr("Up to date"));
            return;
        }
        const QString stage = downloadedDir() + QStringLiteral(".new");
        QDir(stage).removeRecursively();
        QDir().mkpath(stage);
        QSaveFile out(stage + QStringLiteral("/index.json"));
        if (!out.open(QIODevice::WriteOnly) || out.write(json) != json.size() || !out.commit()) {
            finish(tr("Could not save the filter lists"));
            return;
        }
        fetchList(stage, fresh, 0);
    };
    connect(index, &QNetworkReply::finished, this, done);
    connect(sig, &QNetworkReply::finished, this, done);
}

void FilterLists::fetchList(const QString &stage, const Index &index, int i)
{
    if (i == index.lists.size()) {
        const QString target = downloadedDir();
        const QString old = target + QStringLiteral(".old");
        QDir(old).removeRecursively();
        QDir().rename(target, old);
        if (!QDir().rename(stage, target)) {
            QDir().rename(old, target);
            finish(tr("Could not save the filter lists"));
            return;
        }
        QDir(old).removeRecursively();
        loadFrom(target, index);
        finish(tr("Updated"));
        return;
    }
    const QVariantMap l = index.lists.at(i);
    const QUrl base(QString::fromLatin1(kFilterChannel));
    QNetworkReply *r = m_net.get(QNetworkRequest(base.resolved(QUrl(l.value("file").toString()))));
    connect(r, &QNetworkReply::downloadProgress, r, [r](qint64 got, qint64) {
        if (got > kListMax) {
            r->abort();
        }
    });
    connect(r, &QNetworkReply::finished, this, [this, r, stage, index, i, l] {
        r->deleteLater();
        const QByteArray data = r->readAll();
        if (r->error() != QNetworkReply::NoError || sha256(data) != l.value("sha256").toByteArray()) {
            QDir(stage).removeRecursively();
            finish(tr("A filter list did not match the signed index, so none were used"));
            return;
        }
        QSaveFile f(stage + u'/' + l.value("file").toString());
        if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
            QDir(stage).removeRecursively();
            finish(tr("Could not save the filter lists"));
            return;
        }
        fetchList(stage, index, i + 1);
    });
}
