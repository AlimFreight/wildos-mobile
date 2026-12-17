// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Bringing codes in from other authenticators. The formats and their
// quirks follow Aegis' importers (app/src/main/java/.../importers), which
// are tested against the sample files in tests/data; andOTP's decryption
// is Keysmith's (src/keysmith/backups).

#include "otp.h"

#include <QList>
#include <QStringList>

namespace importers
{

enum class Format {
    Unknown,
    AegisPlain,
    AegisEncrypted,
    AndOtpPlain,
    AndOtpEncrypted, // andOTP has no marker: anything that is not JSON may be one
    TwoFasPlain,
    TwoFasEncrypted,
    GoogleMigration, // otpauth-migration:// links from Google Authenticator's export QR codes
    UriList,         // one otpauth:// link per line
};

Format detect(const QByteArray &bytes);
bool needsPassword(Format f);
QString formatName(Format f);

struct Result
{
    QList<otp::Entry> entries;
    QStringList skipped; // one plain sentence per entry that could not be read
    QString error;       // set when nothing could be read
    bool wrongPassword = false;
};

// Decrypts with password when the format needs one. Slow for encrypted
// formats (key derivation): call off the GUI thread.
Result read(const QByteArray &bytes, const QString &password = QString());

// For Google Authenticator: each export QR code holds one batch.
Result readGoogleMigration(const QString &uri);

}
