// SPDX-License-Identifier: GPL-3.0-or-later
#include "importers.h"

#include "crypto.h"
#include "keysmith/backups/backups.h"
#include "vault.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QUrlQuery>

namespace importers
{

namespace
{

QJsonDocument json(const QByteArray &bytes)
{
    QJsonParseError e;
    QJsonDocument d = QJsonDocument::fromJson(bytes, &e);
    return e.error == QJsonParseError::NoError ? d : QJsonDocument();
}

void add(Result &r, otp::Entry e, const QString &label)
{
    if (const QString p = e.problem(); !p.isEmpty()) {
        r.skipped << QStringLiteral("%1: %2").arg(label.isEmpty() ? QStringLiteral("An account") : label, p);
        return;
    }
    r.entries << e;
}

QString label(const QString &issuer, const QString &name)
{
    return issuer.isEmpty() ? name : name.isEmpty() ? issuer : issuer + " (" + name + ")";
}

// andOTP: [{"secret", "issuer", "label", "digits", "type", "algorithm", "period", "counter"}]
Result readAndOtp(const QJsonArray &array)
{
    Result r;
    for (const QJsonValue &v : array) {
        const QJsonObject o = v.toObject();
        const QString type = o.value("type").toString().toLower();
        QString name = o.value("label").toString();
        QString issuer = o.value("issuer").toString();
        // Old andOTP files put "Issuer - name" in the label and have no issuer.
        if (!o.contains("issuer")) {
            const QStringList parts = name.split(" - ");
            if (parts.size() > 1) {
                issuer = parts[0];
                name = parts.mid(1).join(" - ");
            }
        }
        // Its first versions also wrote "Issuer:name" as the label.
        if (!issuer.isEmpty() && name.startsWith(issuer + ':')) {
            name = name.mid(issuer.size() + 1);
        }
        add(r,
            otp::make(type, name, issuer, o.value("secret").toString(), o.value("algorithm").toString("SHA1"),
                      o.value("digits").toInt(6), o.value("period").toInt(30), qint64(o.value("counter").toDouble())),
            label(issuer, name));
    }
    return r;
}

// 2FAS: {"services": [{"name", "secret", "otp": {"account", "issuer", "digits", "period", "algorithm",
// "tokenType", "counter"}}], "schemaVersion"}
Result readTwoFasServices(const QJsonArray &services)
{
    Result r;
    for (const QJsonValue &v : services) {
        const QJsonObject s = v.toObject();
        const QJsonObject o = s.value("otp").toObject();
        QString issuer = s.value("name").toString();
        if (issuer.isEmpty()) {
            issuer = o.value("issuer").toString();
        }
        const QString name = o.value("account").toString();
        const QString token = o.value("tokenType").toString("TOTP").toUpper();
        const QString type = token == u"HOTP" ? QStringLiteral("hotp") : token == u"STEAM" ? QStringLiteral("steam")
                                                                                          : QStringLiteral("totp");
        if (token != u"TOTP" && token != u"HOTP" && token != u"STEAM") {
            r.skipped << QStringLiteral("%1: unsupported code type %2").arg(label(issuer, name), token);
            continue;
        }
        add(r,
            otp::make(type, name, issuer, s.value("secret").toString(), o.value("algorithm").toString("SHA1"),
                      o.value("digits").toInt(6), o.value("period").toInt(30), qint64(o.value("counter").toDouble())),
            label(issuer, name));
    }
    return r;
}

Result fromVaultContent(const vault::Content &c)
{
    Result r;
    for (const otp::Entry &e : c.entries) {
        add(r, e, label(e.issuer(), e.name()));
    }
    return r;
}

Result failure(const QString &why, bool wrongPassword = false)
{
    Result r;
    r.error = why;
    r.wrongPassword = wrongPassword;
    return r;
}

const QString kWrongPassword = QStringLiteral("That password did not open the file.");

// A minimal protobuf reader for Google Authenticator's MigrationPayload
// (Aegis' google_auth.proto): varints and length-delimited fields only.
struct Proto
{
    QByteArrayView data;
    qsizetype pos = 0;
    bool ok = true;

    bool atEnd() const { return pos >= data.size() || !ok; }
    quint64 varint()
    {
        quint64 v = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            if (pos >= data.size()) {
                ok = false;
                return 0;
            }
            const quint8 b = quint8(data[pos++]);
            v |= quint64(b & 0x7f) << shift;
            if (!(b & 0x80)) {
                return v;
            }
        }
        ok = false;
        return 0;
    }
    QByteArrayView bytes()
    {
        const quint64 n = varint();
        if (!ok || n > quint64(data.size() - pos)) {
            ok = false;
            return {};
        }
        const QByteArrayView out = data.sliced(pos, qsizetype(n));
        pos += qsizetype(n);
        return out;
    }
    void skip(int wire)
    {
        switch (wire) {
        case 0: varint(); break;
        case 1: pos += 8; break;
        case 2: bytes(); break;
        case 5: pos += 4; break;
        default: ok = false;
        }
        if (pos > data.size()) {
            ok = false;
        }
    }
};

}

Format detect(const QByteArray &bytes)
{
    const QByteArray trimmed = bytes.trimmed();
    if (trimmed.startsWith("otpauth-migration://")) {
        return Format::GoogleMigration;
    }
    if (trimmed.startsWith("otpauth://")) {
        return Format::UriList;
    }
    const QJsonDocument d = json(bytes);
    if (d.isArray()) {
        return Format::AndOtpPlain;
    }
    if (d.isObject()) {
        const QJsonObject o = d.object();
        if (o.contains("header") && o.contains("db")) {
            return o.value("db").isString() ? Format::AegisEncrypted : Format::AegisPlain;
        }
        if (o.contains("schemaVersion") && o.contains("services")) {
            return o.value("servicesEncrypted").isString() ? Format::TwoFasEncrypted : Format::TwoFasPlain;
        }
        return Format::Unknown;
    }
    // andOTP's encrypted backup: 4 bytes of iterations, 12 of salt, 12 of
    // nonce, the sealed JSON and a 16 byte tag. Text is never one.
    if (bytes.size() <= 44 || bytes.size() > 16 * 1024 * 1024) {
        return Format::Unknown;
    }
    for (char c : bytes) {
        if (quint8(c) < 0x09 || (quint8(c) > 0x0d && quint8(c) < 0x20)) {
            return Format::AndOtpEncrypted;
        }
    }
    return Format::Unknown;
}

bool needsPassword(Format f)
{
    return f == Format::AegisEncrypted || f == Format::AndOtpEncrypted || f == Format::TwoFasEncrypted;
}

QString formatName(Format f)
{
    switch (f) {
    case Format::AegisPlain: return QStringLiteral("Aegis export");
    case Format::AegisEncrypted: return QStringLiteral("Encrypted Aegis export");
    case Format::AndOtpPlain: return QStringLiteral("andOTP backup");
    case Format::AndOtpEncrypted: return QStringLiteral("Encrypted andOTP backup");
    case Format::TwoFasPlain: return QStringLiteral("2FAS backup");
    case Format::TwoFasEncrypted: return QStringLiteral("Encrypted 2FAS backup");
    case Format::GoogleMigration: return QStringLiteral("Google Authenticator export");
    case Format::UriList: return QStringLiteral("List of code links");
    case Format::Unknown: break;
    }
    return QStringLiteral("file");
}

Result read(const QByteArray &bytes, const QString &password)
{
    const Format f = detect(bytes);
    switch (f) {
    case Format::AegisPlain:
    case Format::AegisEncrypted: {
        QString error;
        const auto file = vault::File::parse(bytes, &error);
        if (!file) {
            return failure(error);
        }
        if (!file->encrypted) {
            const auto c = vault::open(*file, crypto::SecureBytes(), &error);
            return c ? fromVaultContent(*c) : failure(error);
        }
        if (!file->hasPasswordSlot()) {
            return failure(QStringLiteral("This Aegis export can only be opened with the fingerprint of the phone that made it. Export it again from Aegis with a password."));
        }
        const auto key = vault::unwrapWithPassword(*file, password);
        if (!key) {
            return failure(kWrongPassword, true);
        }
        const auto c = vault::open(*file, *key, &error);
        return c ? fromVaultContent(*c) : failure(error);
    }
    case Format::AndOtpPlain:
        return readAndOtp(json(bytes).array());
    case Format::AndOtpEncrypted: {
        // Newer andOTP derives the key with PBKDF2 (Keysmith's decrypt);
        // its first versions used plain SHA-256 of the password.
        crypto::SecureBytes plain(backups::AndOTPVault::decrypt(bytes, password.toUtf8()));
        if (plain.isEmpty() && bytes.size() > 28) {
            const auto key = crypto::sha256(password.toUtf8());
            const QByteArrayView all(bytes);
            if (auto old = crypto::open(key, all.sliced(12, all.size() - 28), all.first(12), all.last(16))) {
                plain = std::move(*old);
            }
        }
        if (plain.isEmpty()) {
            return failure(kWrongPassword, true);
        }
        const QJsonDocument d = json(plain.bytes());
        return d.isArray() ? readAndOtp(d.array()) : failure(QStringLiteral("The file opened but holds no andOTP accounts."));
    }
    case Format::TwoFasPlain:
        return readTwoFasServices(json(bytes).object().value("services").toArray());
    case Format::TwoFasEncrypted: {
        const QStringList parts = json(bytes).object().value("servicesEncrypted").toString().split(':');
        if (parts.size() < 3) {
            return failure(QStringLiteral("This 2FAS backup is damaged."));
        }
        const QByteArray data = QByteArray::fromBase64(parts[0].toLatin1());
        const QByteArray salt = QByteArray::fromBase64(parts[1].toLatin1());
        const QByteArray iv = QByteArray::fromBase64(parts[2].toLatin1());
        const auto key = crypto::pbkdf2(crypto::Hash::Sha256, password.toUtf8(), salt, 10000);
        // Java's GCM puts the tag after the ciphertext.
        if (!key || data.size() < 16) {
            return failure(QStringLiteral("This 2FAS backup is damaged."));
        }
        const QByteArrayView d(data);
        const auto plain = crypto::open(*key, d.first(d.size() - 16), iv, d.last(16));
        if (!plain) {
            return failure(kWrongPassword, true);
        }
        return readTwoFasServices(json(plain->bytes()).array());
    }
    case Format::GoogleMigration: {
        Result all;
        for (const QByteArray &line : bytes.split('\n')) {
            if (line.trimmed().isEmpty()) {
                continue;
            }
            Result r = readGoogleMigration(QString::fromUtf8(line.trimmed()));
            all.entries << r.entries;
            all.skipped << r.skipped;
            if (!r.error.isEmpty()) {
                all.skipped << r.error;
            }
        }
        if (all.entries.isEmpty() && all.error.isEmpty()) {
            all.error = QStringLiteral("No accounts were found in that export.");
        }
        return all;
    }
    case Format::UriList: {
        Result r;
        for (const QByteArray &line : bytes.split('\n')) {
            const QString uri = QString::fromUtf8(line.trimmed());
            if (uri.isEmpty()) {
                continue;
            }
            QString why;
            if (auto e = otp::fromUri(uri, &why)) {
                r.entries << *e;
            } else {
                r.skipped << why;
            }
        }
        return r;
    }
    case Format::Unknown:
        break;
    }
    return failure(QStringLiteral("This file is not one this app can import. It reads Aegis, andOTP and 2FAS backups, and Google Authenticator exports."));
}

Result readGoogleMigration(const QString &uri)
{
    const QUrl url(uri.trimmed());
    if (url.scheme() != u"otpauth-migration" || url.host() != u"offline") {
        return failure(QStringLiteral("This is not a Google Authenticator export link."));
    }
    // QUrlQuery turns '+' into a space; base64 needs it back.
    QString data = QUrlQuery(url).queryItemValue("data", QUrl::FullyDecoded);
    data.replace(' ', '+');
    const QByteArray payload = QByteArray::fromBase64(data.toLatin1());
    if (payload.isEmpty()) {
        return failure(QStringLiteral("This Google Authenticator export link is damaged."));
    }
    Result r;
    Proto top{payload};
    while (!top.atEnd()) {
        const quint64 tag = top.varint();
        if (!top.ok) {
            break;
        }
        if ((tag >> 3) != 1 || (tag & 7) != 2) {
            top.skip(int(tag & 7));
            continue;
        }
        Proto p{top.bytes()};
        QByteArray secret;
        QString name, issuer;
        quint64 algorithm = 0, digits = 0, type = 0, counter = 0;
        while (!p.atEnd()) {
            const quint64 t = p.varint();
            const int field = int(t >> 3);
            const int wire = int(t & 7);
            if (wire == 2 && field >= 1 && field <= 3) {
                const QByteArrayView b = p.bytes();
                if (field == 1) {
                    secret = b.toByteArray();
                } else if (field == 2) {
                    name = QString::fromUtf8(b);
                } else {
                    issuer = QString::fromUtf8(b);
                }
            } else if (wire == 0 && field >= 4 && field <= 7) {
                const quint64 v = p.varint();
                (field == 4 ? algorithm : field == 5 ? digits : field == 6 ? type : counter) = v;
            } else {
                p.skip(wire);
            }
        }
        if (!p.ok || !top.ok) {
            return failure(QStringLiteral("This Google Authenticator export link is damaged."));
        }
        // Google puts "Issuer:name" in the name as well as in the issuer.
        if (!issuer.isEmpty() && name.startsWith(issuer + ':')) {
            name = name.mid(issuer.size() + 1);
        }
        const QString who = label(issuer, name);
        const char *algos[] = {"SHA1", "SHA1", "SHA256", "SHA512"};
        if (algorithm > 3) {
            r.skipped << QStringLiteral("%1: MD5 codes are not supported").arg(who);
            continue;
        }
        if (digits > 2 || type > 2) {
            r.skipped << QStringLiteral("%1: unsupported code settings").arg(who);
            continue;
        }
        add(r,
            otp::make(type == 1 ? QStringLiteral("hotp") : QStringLiteral("totp"), name, issuer,
                      otp::base32Encode(secret), QString::fromLatin1(algos[algorithm]), digits == 2 ? 8 : 6, 30,
                      qint64(counter)),
            who);
        secret.fill('\0');
    }
    if (!top.ok) {
        return failure(QStringLiteral("This Google Authenticator export link is damaged."));
    }
    return r;
}

}
