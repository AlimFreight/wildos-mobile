// vCard 3.0 and 4.0 (RFC 2426, RFC 6350) to and from the store's contact
// map. Reading accepts what phones and servers write in practice (Android,
// iOS's item groups with X-ABLabel, Google, Nextcloud, Fastmail); writing
// is vCard 3.0, which every CardDAV server takes, and carries over every
// property this store does not manage from the card it came from, so a
// sync never strips what another app put on the server.
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace vcard
{

// Each BEGIN:VCARD to END:VCARD block in a file, in order.
QStringList split(const QString &text);

// One card. Keys: uid, name, given, family, prefix, suffix, nickname, org,
// title, note, birthday (YYYY-MM-DD or --MM-DD), numbers and emails and
// addresses (lists of {label, value}), groups (list), starred. The photo,
// if the card has one inline, goes to *photo; links to photos elsewhere
// are never fetched.
QVariantMap parse(const QString &card, QByteArray *photo = nullptr);

// previous is the card this contact was read from, if any.
QString write(const QVariantMap &contact, const QByteArray &photo, const QString &previous = {});

// The name to show: the card's own, else given and family, else the
// organisation, the first email or number.
QString displayName(const QVariantMap &contact);

}
