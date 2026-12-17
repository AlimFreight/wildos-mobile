// SPDX-License-Identifier: GPL-3.0-or-later
#include "otp.h"

#include "crypto.h"
#include "keysmith/base32/base32.h"
#include "keysmith/oath/oath.h"
#include "keysmith/uri/uri.h"

#include <QJsonArray>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace otp
{

namespace
{

// Steam Guard codes are TOTP with the 31-bit value written in Steam's own
// 26-character alphabet, five characters long (Aegis' OTP.toSteamString).
class SteamEncoder : public oath::Encoder
{
public:
    // Keysmith's Algorithm reduces the value modulo 10^length before
    // encode() unless the length is 10 or more, and Steam needs all 31 bits;
    // the length is not the one encode() writes.
    SteamEncoder() : oath::Encoder(10) {}
    QString encode(quint32 value) const override
    {
        static const char alphabet[] = "23456789BCDFGHJKMNPQRTVWXY";
        QString out;
        for (int i = 0; i < 5; ++i) {
            out += QLatin1Char(alphabet[value % 26]);
            value /= 26;
        }
        return out;
    }
};

std::optional<QCryptographicHash::Algorithm> hashFor(const QString &name)
{
    const QString n = name.toUpper().remove('-');
    if (n == u"SHA1") {
        return QCryptographicHash::Sha1;
    }
    if (n == u"SHA256") {
        return QCryptographicHash::Sha256;
    }
    if (n == u"SHA512") {
        return QCryptographicHash::Sha512;
    }
    return std::nullopt;
}

}

void Entry::setCounter(qint64 v)
{
    QJsonObject i = info();
    i["counter"] = double(v);
    json["info"] = i;
}

QString Entry::problem() const
{
    const QString t = type();
    if (t != u"totp" && t != u"hotp" && t != u"steam") {
        return QStringLiteral("unsupported code type %1").arg(t);
    }
    if (!hashFor(algorithm())) {
        return QStringLiteral("unsupported algorithm %1").arg(algorithm());
    }
    if (t != u"steam" && (digits() < 6 || digits() > 10)) {
        return QStringLiteral("unsupported length of %1 digits").arg(digits());
    }
    if (t != u"hotp" && (period() < 1 || period() > 86400)) {
        return QStringLiteral("unsupported period of %1 seconds").arg(period());
    }
    const auto key = base32Decode(secret());
    if (!key || key->isEmpty()) {
        return QStringLiteral("the secret is not valid Base32");
    }
    return {};
}

Entry make(const QString &type, const QString &name, const QString &issuer, const QString &secret,
           const QString &algorithm, int digits, int period, qint64 counter)
{
    QJsonObject info{{"secret", normaliseSecret(secret)}, {"algo", algorithm.toUpper()}, {"digits", digits}};
    if (type == u"hotp") {
        info["counter"] = double(counter);
    } else {
        info["period"] = period;
    }
    if (type == u"steam") {
        info["digits"] = 5;
        info["algo"] = "SHA1";
    }
    Entry e;
    e.json = QJsonObject{{"type", type},
                         {"uuid", QUuid::createUuid().toString(QUuid::WithoutBraces)},
                         {"name", name},
                         {"issuer", issuer},
                         {"note", ""},
                         {"favorite", false},
                         {"icon", QJsonValue::Null},
                         {"info", info},
                         {"groups", QJsonArray()}};
    return e;
}

std::optional<QString> code(const Entry &e, qint64 unixSeconds)
{
    if (!e.problem().isEmpty()) {
        return std::nullopt;
    }
    const auto hash = hashFor(e.algorithm());
    QSharedPointer<const oath::Encoder> encoder;
    if (e.type() == u"steam") {
        encoder.reset(new SteamEncoder);
    } else {
        encoder.reset(new oath::Encoder(uint(e.digits())));
    }
    const auto algorithm = oath::Algorithm::create(*hash, std::nullopt, encoder);
    if (!algorithm) {
        return std::nullopt;
    }
    const quint64 counter = e.type() == u"hotp" ? quint64(e.counter()) : quint64(unixSeconds / e.period());
    auto key = base32Decode(e.secret());
    crypto::SecureBytes secret(*key);
    key->fill('\0');
    return algorithm->compute(counter, secret.data(), int(secret.size()));
}

QString base32Encode(QByteArrayView bytes)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    QString out;
    quint32 buffer = 0;
    int bits = 0;
    for (char c : bytes) {
        buffer = (buffer << 8) | quint8(c);
        bits += 8;
        while (bits >= 5) {
            out += QLatin1Char(alphabet[(buffer >> (bits - 5)) & 31]);
            bits -= 5;
        }
    }
    if (bits > 0) {
        out += QLatin1Char(alphabet[(buffer << (5 - bits)) & 31]);
    }
    return out;
}

QString normaliseSecret(const QString &text)
{
    QString s = text.toUpper();
    s.remove(' ').remove('-').remove('\t').remove('=');
    return s;
}

std::optional<QByteArray> base32Decode(const QString &text)
{
    QString s = normaliseSecret(text);
    if (s.isEmpty()) {
        return std::nullopt;
    }
    // Keysmith's decoder wants whole 8-character groups.
    while (s.size() % 8 != 0) {
        s += '=';
    }
    return base32::decode(s);
}

std::optional<Entry> fromUri(const QString &text, QString *error)
{
    auto fail = [error](const QString &why) -> std::optional<Entry> {
        if (error) {
            *error = why;
        }
        return std::nullopt;
    };
    QString uri = text.trimmed();
    bool steam = false;
    // Aegis and others write Steam accounts as otpauth://steam/...; Keysmith's
    // parser knows TOTP and HOTP only, and a Steam code is TOTP underneath.
    if (uri.startsWith(u"otpauth://steam/", Qt::CaseInsensitive)) {
        steam = true;
        uri = "otpauth://totp/" + uri.mid(16);
    }
    if (uri.startsWith(u"otpauth://", Qt::CaseInsensitive)) {
        uri.replace(0, 14, uri.left(14).toLower());
    }
    const auto parts = uri::QrParts::parse(uri);
    if (!parts) {
        return fail(QStringLiteral("This is not a sign-in code link."));
    }
    const QUrlQuery query(QUrl(uri).query());
    const QString encoder = query.queryItemValue("encoder").toLower();
    if (encoder == u"steam") {
        steam = true;
    }
    const bool hotp = parts->type() == uri::QrParts::Hotp;
    const QString type = steam ? QStringLiteral("steam") : hotp ? QStringLiteral("hotp") : QStringLiteral("totp");
    const QString algorithm = parts->algorithm().isEmpty() ? QStringLiteral("SHA1") : parts->algorithm();
    const int digits = parts->tokenLength().isEmpty() ? 6 : parts->tokenLength().toInt();
    const int period = parts->timeStep().isEmpty() ? 30 : parts->timeStep().toInt();
    const qint64 counter = parts->counter().isEmpty() ? 0 : parts->counter().toLongLong();
    Entry e = make(type, parts->name(), parts->issuer(), parts->secret(), algorithm, digits, period, counter);
    if (const QString p = e.problem(); !p.isEmpty()) {
        return fail(QStringLiteral("This code cannot be used: %1.").arg(p));
    }
    return e;
}

QString toUri(const Entry &e)
{
    const QString type = e.type() == u"steam" ? QStringLiteral("steam") : e.type();
    QString label = QString::fromUtf8(QUrl::toPercentEncoding(e.name()));
    if (!e.issuer().isEmpty()) {
        label = QString::fromUtf8(QUrl::toPercentEncoding(e.issuer())) + ':' + label;
    }
    QUrlQuery q;
    q.addQueryItem("secret", e.secret());
    if (!e.issuer().isEmpty()) {
        q.addQueryItem("issuer", QString::fromUtf8(QUrl::toPercentEncoding(e.issuer())));
    }
    q.addQueryItem("algorithm", e.algorithm());
    q.addQueryItem("digits", QString::number(e.digits()));
    if (e.type() == u"hotp") {
        q.addQueryItem("counter", QString::number(e.counter()));
    } else {
        q.addQueryItem("period", QString::number(e.period()));
    }
    return "otpauth://" + type + "/" + label + "?" + q.toString(QUrl::FullyEncoded);
}

}
