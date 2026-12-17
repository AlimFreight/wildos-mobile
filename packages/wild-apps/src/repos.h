#pragma once

#include "common.h"
#include "trust.h"

#include <QJsonArray>
#include <QJsonObject>

#include <functional>

namespace Repos {
// Downloads a URL (http, https or file) into memory. Empty on failure,
// with the reason in *error and *notFound set for a 404 or missing file.
// progress(received, total) is called as it goes. Nothing that tells
// phones apart is sent: no cookies, a fixed user agent and language.
QByteArray fetch(const QString &url, QString *error, const std::function<void(qint64, qint64)> &progress = {},
                 bool *notFound = nullptr);

// Fetches a path inside a repository from its address, then from each of
// its mirrors in turn. Everything is checked against signatures, so a
// mirror is trusted with nothing.
QByteArray fetchFrom(const Repo &repo, const QString &path, QString *error,
                     const std::function<void(qint64, qint64)> &progress = {}, bool *notFound = nullptr);

// Fetches every repository's revocation list, channel index and the
// shards of it this phone does not have yet, checks them all against the
// repository's root key, and keeps them with the icons they name. Returns
// false if any failed; the old copy of a failed repository stays in use.
bool refresh(QStringList *errors);

// The same for one repository; returns an error, or empty.
QString refreshOne(const Repo &repo);

// Checks a repository this phone does not hold yet the way refresh would,
// its revocation list if it publishes one and then its channel index
// against its roots, and saves nothing. Returns the index body, or an
// empty object with *error set.
QJsonObject probe(const Repo &repo, Trust::Cert *cert, QString *error);

// The cached index of one repository, checked again (the cache is the
// user's to change). False with *error if it is missing or fails.
bool cachedIndex(const Repo &repo, QJsonObject *body, Trust::Cert *cert, QString *error);

// {"apps": [...], "featured": [...], "picks": [...]}: every app in every
// cached, verified index, each with its repository's name, title and
// whether it is official, absolute bundle and screenshot URLs and a local
// icon path. When repositories list the same app, an official one wins,
// then the one an installed copy came from, then the newer versionCode,
// so a repository the person added can never take over an app from
// Wild OS or from another source. featured and picks (the Store's front)
// come from official repositories only.
QJsonObject available();

// One app's entry from available(), or an empty object.
QJsonObject find(const QString &id);
}
