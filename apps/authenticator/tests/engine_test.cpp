// SPDX-License-Identifier: GPL-3.0-or-later
// The engine against published vectors (RFC 4226, RFC 6238) and against
// the sample backups in Aegis' own importer tests (tests/data, from
// Aegis' app/src/test/resources), checked with Aegis' expected entries
// (its vectors/VaultEntries.java).

#include "importers.h"
#include "otp.h"
#include "vault.h"

#include <QFile>
#include <QJsonDocument>
#include <QTest>

namespace
{

struct Expected
{
    const char *secret, *type, *algo;
    int digits, periodOrCounter;
    const char *name, *issuer;
};

// Aegis' VaultEntries.get(), the accounts every sample file holds.
const Expected kVectors[] = {
    {"4SJHB4GSD43FZBAI7C2HLRJGPQ", "totp", "SHA1", 6, 30, "Mason", "Deno"},
    {"5OM4WOOGPLQEF6UGN3CPEOOLWU", "totp", "SHA256", 7, 20, "James", "SPDX"},
    {"7ELGJSGXNCCTV3O6LKJWYFV2RA", "totp", "SHA512", 8, 50, "Elijah", "Airbnb"},
    {"YOOMIXWS5GN6RTBPUFFWKTW5M4", "hotp", "SHA1", 6, 1, "James", "Issuu"},
    {"KUVJJOM753IHTNDSZVCNKL7GII", "hotp", "SHA256", 7, 50, "Benjamin", "Air Canada"},
    {"5VAML3X35THCEBVRLV24CGBKOY", "hotp", "SHA512", 8, 10300, "Mason", "WWE"},
    {"JRZCL47CMXVOQMNPZR2F7J4RGI", "steam", "SHA1", 5, 30, "Sophia", "Boeing"},
};

QByteArray readData(const char *name)
{
    QFile f(QStringLiteral(TEST_DATA "/") + QLatin1String(name));
    if (!f.open(QIODevice::ReadOnly)) {
        qFatal("missing test file %s", name);
    }
    return f.readAll();
}

}

class EngineTest : public QObject
{
    Q_OBJECT

    void checkVectors(const importers::Result &r, qsizetype count = qsizetype(std::size(kVectors)), bool steamAsTotp = false)
    {
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QVERIFY2(r.skipped.isEmpty(), qPrintable(r.skipped.join("; ")));
        QCOMPARE(r.entries.size(), count);
        for (const otp::Entry &e : r.entries) {
            auto it = std::find_if(std::cbegin(kVectors), std::cend(kVectors),
                                   [&e](const Expected &x) { return e.secret() == QLatin1String(x.secret); });
            QVERIFY2(it != std::cend(kVectors), qPrintable(e.secret()));
            const Expected &x = *it;
            const QString type = steamAsTotp && QLatin1String(x.type) == u"steam" ? QStringLiteral("totp") : x.type;
            QCOMPARE(e.type(), type);
            QCOMPARE(e.algorithm(), QLatin1String(x.algo));
            if (type != u"steam") {
                QCOMPARE(e.digits(), x.digits);
            }
            if (type == u"hotp") {
                QCOMPARE(e.counter(), qint64(x.periodOrCounter));
            } else {
                QCOMPARE(e.period(), x.periodOrCounter);
            }
            QCOMPARE(e.name(), QLatin1String(x.name));
            QCOMPARE(e.issuer(), QLatin1String(x.issuer));
            QVERIFY(otp::code(e, 1700000000).has_value());
        }
    }

private slots:
    void rfc4226()
    {
        const QString secret = otp::base32Encode("12345678901234567890");
        const char *codes[] = {"755224", "287082", "359152", "969429", "338314",
                               "254676", "287922", "162583", "399871", "520489"};
        for (int i = 0; i < 10; ++i) {
            const auto e = otp::make("hotp", "", "", secret, "SHA1", 6, 30, i);
            QCOMPARE(otp::code(e, 0).value(), QLatin1String(codes[i]));
        }
    }

    void rfc6238()
    {
        struct { const char *key, *algo; qint64 t; const char *code; } v[] = {
            {"12345678901234567890", "SHA1", 59, "94287082"},
            {"12345678901234567890123456789012", "SHA256", 59, "46119246"},
            {"1234567890123456789012345678901234567890123456789012345678901234", "SHA512", 59, "90693936"},
            {"12345678901234567890", "SHA1", 1111111109, "07081804"},
            {"12345678901234567890123456789012", "SHA256", 1234567890, "91819424"},
            {"1234567890123456789012345678901234567890123456789012345678901234", "SHA512", 20000000000, "47863826"},
        };
        for (const auto &x : v) {
            const auto e = otp::make("totp", "", "", otp::base32Encode(x.key), x.algo, 8, 30);
            QCOMPARE(otp::code(e, x.t).value(), QLatin1String(x.code));
        }
    }

    void steam()
    {
        // Worked out separately in Python from Aegis' OTP.toSteamString.
        const auto e = otp::make("steam", "Sophia", "Boeing", "JRZCL47CMXVOQMNPZR2F7J4RGI");
        QCOMPARE(otp::code(e, 1700000000).value(), QStringLiteral("747JR"));
    }

    void base32RoundTrip()
    {
        const QByteArray raw = QByteArray::fromHex("e49270f0d21f365c8408f8b475c5267c");
        QCOMPARE(otp::base32Encode(raw), QStringLiteral("4SJHB4GSD43FZBAI7C2HLRJGPQ"));
        QCOMPARE(otp::base32Decode("4sjh b4gs d43f zbai 7c2h lrjg pq").value(), raw);
        QVERIFY(!otp::base32Decode("not base32 at all 1").has_value());
    }

    void uris()
    {
        auto e = otp::fromUri("otpauth://totp/ACME%20Co:john@example.com?secret=HXDMVJECJJWSRB3HWIZR4IFUGFTMXBOZ"
                              "&issuer=ACME%20Co&algorithm=SHA1&digits=6&period=30");
        QVERIFY(e);
        QCOMPARE(e->issuer(), QStringLiteral("ACME Co"));
        QCOMPARE(e->name(), QStringLiteral("john@example.com"));
        auto h = otp::fromUri("otpauth://hotp/Issuu:James?secret=YOOMIXWS5GN6RTBPUFFWKTW5M4&counter=1&digits=6");
        QVERIFY(h);
        QCOMPARE(h->type(), QStringLiteral("hotp"));
        QCOMPARE(h->counter(), 1);
        auto s = otp::fromUri("otpauth://steam/Boeing:Sophia?secret=JRZCL47CMXVOQMNPZR2F7J4RGI&issuer=Boeing");
        QVERIFY(s);
        QCOMPARE(s->type(), QStringLiteral("steam"));
        auto back = otp::fromUri(otp::toUri(*e));
        QVERIFY(back);
        QCOMPARE(back->secret(), e->secret());
        QCOMPARE(back->issuer(), e->issuer());
        QVERIFY(!otp::fromUri("https://example.com/"));
        QVERIFY(!otp::fromUri("otpauth://totp/x?secret=!!!"));
    }

    void aegisPlain() { checkVectors(importers::read(readData("aegis_plain.json"))); }
    void aegisEncrypted()
    {
        const QByteArray bytes = readData("aegis_encrypted.json");
        QCOMPARE(importers::detect(bytes), importers::Format::AegisEncrypted);
        QVERIFY(importers::read(bytes, "wrong").wrongPassword);
        checkVectors(importers::read(bytes, "test"));
    }
    void andOtpPlain() { checkVectors(importers::read(readData("andotp_plain.json"))); }
    void andOtpEncrypted()
    {
        const QByteArray bytes = readData("andotp_encrypted.bin");
        QCOMPARE(importers::detect(bytes), importers::Format::AndOtpEncrypted);
        QVERIFY(importers::read(bytes, "wrong").wrongPassword);
        checkVectors(importers::read(bytes, "test"));
    }
    void andOtpEncryptedOld()
    {
        const auto r = importers::read(readData("andotp_encrypted_old.bin"), "test");
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QVERIFY2(r.skipped.isEmpty(), qPrintable(r.skipped.join("; ")));
        // Old andOTP had no Steam accounts, and stored "issuer:name" as the
        // label (as Aegis' test says), which the importer splits again.
        checkVectors(r, 6);
    }
    void twoFasPlain() { // 2FAS has no TOTP with SHA-256 or SHA-512, so its sample leaves those two out.
        checkVectors(importers::read(readData("2fas_authenticator_plain_v4.2fas")), 5); }
    void twoFasEncrypted()
    {
        const QByteArray bytes = readData("2fas_authenticator_encrypted_v4.2fas");
        QCOMPARE(importers::detect(bytes), importers::Format::TwoFasEncrypted);
        QVERIFY(importers::read(bytes, "wrong").wrongPassword);
        checkVectors(importers::read(bytes, "test"), 5);
    }

    void googleMigration()
    {
        // Two accounts written with Google's MigrationPayload layout.
        const auto r = importers::readGoogleMigration(
            "otpauth-migration://offline?data=CioKEOSScPDSHzZchAj4tHXFJnwSCkRlbm86TWFzb24aBERlbm8gASgBMAIKJwoQ7UDF7vvs"
            "ziIGsV11wRgqdhIFTWFzb24aA1dXRSADKAIwATi8UBABGAEoew%3D%3D");
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(r.entries.size(), 2);
        QCOMPARE(r.entries[0].secret(), QStringLiteral("4SJHB4GSD43FZBAI7C2HLRJGPQ"));
        QCOMPARE(r.entries[0].name(), QStringLiteral("Mason"));
        QCOMPARE(r.entries[0].issuer(), QStringLiteral("Deno"));
        QCOMPARE(r.entries[1].type(), QStringLiteral("hotp"));
        QCOMPARE(r.entries[1].algorithm(), QStringLiteral("SHA512"));
        QCOMPARE(r.entries[1].digits(), 8);
        QCOMPARE(r.entries[1].counter(), 10300);
        QVERIFY(!importers::readGoogleMigration("otpauth-migration://offline?data=AAAA").error.isEmpty()
                || importers::readGoogleMigration("otpauth-migration://offline?data=AAAA").entries.isEmpty());
    }

    // Our own vault is an Aegis vault: what we write, Aegis' format reads.
    void vaultRoundTrip()
    {
        const crypto::SecureBytes master(crypto::randomBytes(32));
        const auto slot = vault::passwordSlot(master, "correct horse");
        QVERIFY(slot);
        vault::Content c;
        c.extra = QJsonObject{{"version", 3}};
        c.entries << otp::make("totp", "Mason", "Deno", "4SJHB4GSD43FZBAI7C2HLRJGPQ");
        const auto bytes = vault::serialise(c, master, QJsonArray{*slot});
        QVERIFY(bytes);
        QCOMPARE(importers::detect(*bytes), importers::Format::AegisEncrypted);
        const auto file = vault::File::parse(*bytes, nullptr);
        QVERIFY(file && file->encrypted);
        QVERIFY(!vault::unwrapWithPassword(*file, "wrong"));
        const auto key = vault::unwrapWithPassword(*file, "correct horse");
        QVERIFY(key);
        const auto back = vault::open(*file, *key, nullptr);
        QVERIFY(back);
        QCOMPARE(back->entries.size(), 1);
        QCOMPARE(back->entries[0].secret(), QStringLiteral("4SJHB4GSD43FZBAI7C2HLRJGPQ"));

        // A tampered file must not open.
        QJsonObject root = QJsonDocument::fromJson(*bytes).object();
        QByteArray db = QByteArray::fromBase64(root["db"].toString().toLatin1());
        db[3] = char(db[3] ^ 1);
        root["db"] = QString::fromLatin1(db.toBase64());
        const auto bad = vault::File::parse(QJsonDocument(root).toJson(), nullptr);
        QVERIFY(!vault::open(*bad, *key, nullptr));

        // A second credential slot (the PIN keystore's) opens the same vault.
        const crypto::SecureBytes wrap(crypto::randomBytes(32));
        const auto raw = vault::rawSlot(master, wrap, vault::Biometric);
        const auto both = vault::serialise(c, master, QJsonArray{*slot, *raw});
        const auto f2 = vault::File::parse(*both, nullptr);
        const auto k2 = vault::unwrapWithKey(*f2, raw->value("uuid").toString(), wrap);
        QVERIFY(k2);
        QCOMPARE(k2->bytes(), master.bytes());
    }

    void hostileFiles()
    {
        // scrypt parameters that would exhaust the phone are refused, not run.
        QByteArray bytes = readData("aegis_encrypted.json");
        QJsonObject root = QJsonDocument::fromJson(bytes).object();
        QJsonObject header = root["header"].toObject();
        QJsonArray keySlots = header["slots"].toArray();
        QJsonObject s = keySlots[0].toObject();
        s["n"] = double(1ull << 30);
        keySlots[0] = s;
        header["slots"] = keySlots;
        root["header"] = header;
        QVERIFY(importers::read(QJsonDocument(root).toJson(), "test").wrongPassword);
        QCOMPARE(importers::detect("hello"), importers::Format::Unknown);
        QVERIFY(!importers::read("{\"something\": 1}").error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(EngineTest)
#include "engine_test.moc"
