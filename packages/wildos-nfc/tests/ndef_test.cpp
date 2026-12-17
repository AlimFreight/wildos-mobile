#include "ndef.h"

#include <QTest>

using namespace ndef;

namespace
{
constexpr quint8 MB = 0x80, ME = 0x40, CF = 0x20, SR = 0x10, IL = 0x08;

// One record as a tag stores it; short form when the payload fits.
QByteArray record(quint8 flags, quint8 tnf, const QByteArray &type, const QByteArray &payload,
                  const QByteArray &id = {})
{
    QByteArray out;
    const bool shortRecord = payload.size() < 256;
    out += char(flags | tnf | (shortRecord ? SR : 0) | (id.isEmpty() ? 0 : IL));
    out += char(type.size());
    if (shortRecord) {
        out += char(payload.size());
    } else {
        const quint32 n = quint32(payload.size());
        out += char(n >> 24);
        out += char(n >> 16);
        out += char(n >> 8);
        out += char(n);
    }
    if (!id.isEmpty()) {
        out += char(id.size());
    }
    return out + type + id + payload;
}

QByteArray only(quint8 tnf, const QByteArray &type, const QByteArray &payload)
{
    return record(MB | ME, tnf, type, payload);
}

QByteArray uriPayload(quint8 prefix, const QByteArray &rest)
{
    return QByteArray(1, char(prefix)) + rest;
}

QByteArray textPayload(const QByteArray &lang, const QByteArray &utf8)
{
    return QByteArray(1, char(lang.size())) + lang + utf8;
}

QByteArray tlv(quint16 id, const QByteArray &value)
{
    QByteArray out;
    out += char(id >> 8);
    out += char(id);
    out += char(value.size() >> 8);
    out += char(value.size());
    return out + value;
}

QByteArray u16(quint16 v)
{
    QByteArray out;
    out += char(v >> 8);
    out += char(v);
    return out;
}

QByteArray wsc(const QByteArray &ssid, const QByteArray &key, quint16 auth, quint16 enc)
{
    const QByteArray cred = tlv(0x1026, QByteArray(1, '\x01')) + tlv(0x1045, ssid) + tlv(0x1003, u16(auth))
        + tlv(0x100F, u16(enc)) + tlv(0x1027, key) + tlv(0x1020, QByteArray::fromHex("ffffffffffff"));
    return tlv(0x104A, QByteArray(1, '\x10')) + tlv(0x100E, cred);
}
} // namespace

class NdefTest : public QObject
{
    Q_OBJECT
private slots:
    void urlFromRealTagBytes()
    {
        // https://www.wildos.org as NFC Tools writes it to an NTAG213.
        const Action a = interpret(QByteArray::fromHex("d1010b550277696c646f732e6f7267"));
        QCOMPARE(a.kind, Kind::Web);
        QCOMPARE(a.uri, QStringLiteral("https://www.wildos.org"));
    }

    void uriPrefixes()
    {
        QCOMPARE(uriFromPayload(uriPayload(0x04, "example.com/menu")), QStringLiteral("https://example.com/menu"));
        QCOMPARE(uriFromPayload(uriPayload(0x00, "geo:51.5,-0.12")), QStringLiteral("geo:51.5,-0.12"));
        QCOMPARE(uriFromPayload(uriPayload(0x23, "sn:1")), QStringLiteral("urn:nfc:sn:1"));
        // An unknown abbreviation keeps the rest as it is.
        QCOMPARE(uriFromPayload(uriPayload(0x7F, "x")), QStringLiteral("x"));
        QCOMPARE(uriFromPayload({}), QString());
    }

    void phoneNumber()
    {
        const Action a = interpret(only(TnfWellKnown, "U", uriPayload(0x05, "+44%207700%20900123")));
        QCOMPARE(a.kind, Kind::Phone);
        QCOMPARE(a.text, QStringLiteral("+44 7700 900123"));
        QCOMPARE(a.uri, QStringLiteral("tel:+44%207700%20900123"));
    }

    void smsAndMail()
    {
        Action a = interpret(only(TnfWellKnown, "U", uriPayload(0x00, "sms:+447700900123?body=IN")));
        QCOMPARE(a.kind, Kind::Sms);
        QCOMPARE(a.text, QStringLiteral("+447700900123"));
        a = interpret(only(TnfWellKnown, "U", uriPayload(0x06, "hello@example.com?subject=Hi")));
        QCOMPARE(a.kind, Kind::Mail);
        QCOMPARE(a.text, QStringLiteral("hello@example.com"));
    }

    void dangerousSchemesAreOnlyShown()
    {
        Action a = interpret(only(TnfWellKnown, "U", uriPayload(0x1D, "/home/user/.ssh/id_ed25519")));
        QCOMPARE(a.kind, Kind::Text);
        QVERIFY(a.uri.isEmpty());
        a = interpret(only(TnfWellKnown, "U", uriPayload(0x00, "javascript:alert(1)")));
        QCOMPARE(a.kind, Kind::Text);
        a = interpret(only(TnfWellKnown, "U", uriPayload(0x03, "")));
        QCOMPARE(a.kind, Kind::Text);
        a = interpret(only(TnfWellKnown, "U", uriPayload(0x05, "")));
        QCOMPARE(a.kind, Kind::Text);
    }

    void textRecord()
    {
        const Action a = interpret(only(TnfWellKnown, "T", textPayload("en", "Table 12, ask for Sam")));
        QCOMPARE(a.kind, Kind::Text);
        QCOMPARE(a.text, QStringLiteral("Table 12, ask for Sam"));
    }

    void utf16Text()
    {
        QByteArray body = QByteArray::fromHex("feff00480069");
        QByteArray payload = QByteArray(1, char(0x80 | 2)) + "en" + body;
        QCOMPARE(textFromPayload(payload), QStringLiteral("Hi"));
        payload = QByteArray(1, char(0x80 | 2)) + "en" + QByteArray::fromHex("00480069");
        QCOMPARE(textFromPayload(payload), QStringLiteral("Hi"));
        payload = QByteArray(1, char(0x80 | 2)) + "en" + QByteArray::fromHex("fffe48006900");
        QCOMPARE(textFromPayload(payload), QStringLiteral("Hi"));
        // A language code longer than the payload.
        QCOMPARE(textFromPayload(QByteArray(1, char(10)) + "en"), QString());
    }

    void smartPoster()
    {
        const QByteArray inner = record(MB, TnfWellKnown, "U", uriPayload(0x04, "cafe.example/menu"))
            + record(ME, TnfWellKnown, "T", textPayload("en", "Today's menu"));
        const Action a = interpret(only(TnfWellKnown, "Sp", inner));
        QCOMPARE(a.kind, Kind::Web);
        QCOMPARE(a.uri, QStringLiteral("https://cafe.example/menu"));
        QCOMPARE(a.title, QStringLiteral("Today's menu"));
    }

    void firstMeaningfulRecordWins()
    {
        // An Android Application Record first, as Android apps write them.
        const QByteArray msg = record(MB, TnfExternal, "android.com:pkg", "com.example.app")
            + record(0, TnfWellKnown, "U", uriPayload(0x04, "example.com"))
            + record(ME, TnfWellKnown, "T", textPayload("en", "ignored"));
        QCOMPARE(parseMessage(msg).size(), 3);
        const Action a = interpret(msg);
        QCOMPARE(a.kind, Kind::Web);
        QCOMPARE(a.uri, QStringLiteral("https://example.com"));
    }

    void wifiFromWscRecord()
    {
        const Action a = interpret(only(TnfMedia, "application/vnd.wfa.wsc",
                                        wsc("Home Net", "correct horse battery", 0x0020, 0x0008)));
        QCOMPARE(a.kind, Kind::Wifi);
        QCOMPARE(a.wifi.ssid, QStringLiteral("Home Net"));
        QCOMPARE(a.wifi.key, QStringLiteral("correct horse battery"));
        QVERIFY(!a.wifi.open);
        QVERIFY(a.wifi.supported);
    }

    void wifiMixedCaseMimeAndOpenNetwork()
    {
        const Action a = interpret(only(TnfMedia, "Application/Vnd.WFA.WSC", wsc("Cafe", "", 0x0001, 0x0001)));
        QCOMPARE(a.kind, Kind::Wifi);
        QVERIFY(a.wifi.open);
        QVERIFY(a.wifi.supported);
        QVERIFY(a.wifi.key.isEmpty());
    }

    void wifiEnterpriseAndWepNotOffered()
    {
        Wifi w = wifiFromWsc(wsc("Corp", "", 0x0010, 0x0008));
        QCOMPARE(w.ssid, QStringLiteral("Corp"));
        QVERIFY(!w.supported);
        w = wifiFromWsc(wsc("Old", "abcde", 0x0001, 0x0002));
        QVERIFY(!w.supported);
        // A WPA passphrase under 8 characters cannot be right.
        w = wifiFromWsc(wsc("Short", "1234", 0x0020, 0x0008));
        QVERIFY(!w.supported);
    }

    void wifiTruncatedTlv()
    {
        QByteArray bytes = wsc("Home", "password1", 0x0020, 0x0008);
        bytes.chop(10);
        const Wifi w = wifiFromWsc(bytes);
        // The credential TLV now runs past the end and is dropped whole.
        QVERIFY(w.ssid.isEmpty());
        QVERIFY(wifiFromWsc(QByteArray::fromHex("10")).ssid.isEmpty());
    }

    void wifiQrString()
    {
        Wifi w = wifiFromQrString(QStringLiteral("WIFI:T:WPA;S:My\\;Net;P:pa\\:ss\\\\word;;"));
        QCOMPARE(w.ssid, QStringLiteral("My;Net"));
        QCOMPARE(w.key, QStringLiteral("pa:ss\\word"));
        QVERIFY(w.supported);
        QVERIFY(!w.open);
        w = wifiFromQrString(QStringLiteral("WIFI:S:Lobby;T:nopass;H:true;;"));
        QVERIFY(w.open);
        QVERIFY(w.hidden);
        const Action a = interpret(only(TnfWellKnown, "T", textPayload("en", "WIFI:S:Guest;T:WPA;P:welcome123;;")));
        QCOMPARE(a.kind, Kind::Wifi);
        QCOMPARE(a.wifi.ssid, QStringLiteral("Guest"));
    }

    void vcard()
    {
        const QByteArray card = "BEGIN:VCARD\r\nVERSION:3.0\r\nN:Okafor;Ana;;;\r\nFN:Ana Okafor\r\n"
                                "item1.TEL;TYPE=CELL:+44 7700 900456\r\nEMAIL;TYPE=INTERNET:ana@exa\r\n mple.com\r\n"
                                "END:VCARD\r\n";
        const Action a = interpret(only(TnfMedia, "text/x-vCard", card));
        QCOMPARE(a.kind, Kind::Contact);
        QCOMPARE(a.contact.name, QStringLiteral("Ana Okafor"));
        QCOMPARE(a.contact.phone, QStringLiteral("+44 7700 900456"));
        QCOMPARE(a.contact.email, QStringLiteral("ana@example.com"));
        QCOMPARE(a.vcard, QString::fromUtf8(card));
    }

    void vcardWithoutFn()
    {
        const Contact c = contactFromVCard(QStringLiteral("BEGIN:VCARD\nVERSION:4.0\nN:Smith\\, Jr;John;;;\n"
                                                          "TEL;VALUE=uri:tel:+1-555-0100\nEND:VCARD\n"));
        QCOMPARE(c.name, QStringLiteral("John Smith, Jr"));
        QCOMPARE(c.phone, QStringLiteral("+1-555-0100"));
    }

    void emptyVCardIsNothing()
    {
        QCOMPARE(interpret(only(TnfMedia, "text/vcard", "BEGIN:VCARD\nEND:VCARD\n")).kind, Kind::None);
    }

    void plainTextMime()
    {
        const Action a = interpret(only(TnfMedia, "text/plain", "Locker 4"));
        QCOMPARE(a.kind, Kind::Text);
        QCOMPARE(a.text, QStringLiteral("Locker 4"));
    }

    void absoluteUriRecord()
    {
        const Action a = interpret(only(TnfAbsoluteUri, "https://example.org/a", {}));
        QCOMPARE(a.kind, Kind::Web);
        QCOMPARE(a.uri, QStringLiteral("https://example.org/a"));
    }

    void longRecordAndId()
    {
        const QByteArray big(300, 'x');
        const QByteArray msg = record(MB | ME, TnfWellKnown, "T", textPayload("en", big), "id1");
        const QList<Record> recs = parseMessage(msg);
        QCOMPARE(recs.size(), 1);
        QCOMPARE(recs.first().id, QByteArray("id1"));
        QCOMPARE(textFromPayload(recs.first().payload), QString::fromLatin1(big));
    }

    void chunkedRecord()
    {
        const QByteArray payload = uriPayload(0x04, "example.com/long/path");
        const QByteArray msg = record(MB | CF, TnfWellKnown, "U", payload.left(5))
            + record(CF, TnfUnchanged, {}, payload.mid(5, 6)) + record(ME, TnfUnchanged, {}, payload.mid(11));
        const QList<Record> recs = parseMessage(msg);
        QCOMPARE(recs.size(), 1);
        QCOMPARE(recs.first().payload, payload);
        QCOMPARE(interpret(msg).uri, QStringLiteral("https://example.com/long/path"));
    }

    void malformed()
    {
        QVERIFY(parseMessage({}).isEmpty());
        QVERIFY(parseMessage(QByteArray::fromHex("d1")).isEmpty());
        // Claims 0x20 bytes of payload, has three.
        QVERIFY(parseMessage(QByteArray::fromHex("d1012055046162")).isEmpty());
        // Long form claiming 4 GiB.
        QVERIFY(parseMessage(QByteArray::fromHex("c101ffffffff55")).isEmpty());
        // A lone middle chunk.
        QVERIFY(parseMessage(QByteArray::fromHex("5600014141")).isEmpty());
        // A good record, then garbage: the good one is kept.
        const QByteArray msg = record(MB, TnfWellKnown, "T", textPayload("en", "ok")) + QByteArray::fromHex("11ff");
        QCOMPARE(parseMessage(msg).size(), 1);
        QCOMPARE(interpret(QByteArray::fromHex("d00000")).kind, Kind::None);
    }

    void keysMatchForTheSameTag()
    {
        const QByteArray bytes = only(TnfMedia, "application/vnd.wfa.wsc", wsc("Home", "password1", 0x0020, 0x0008));
        Action fromHandover;
        fromHandover.kind = Kind::Wifi;
        fromHandover.wifi = wifiFromWsc(wsc("Home", "password1", 0x0020, 0x0008));
        QCOMPARE(interpret(bytes).key(), fromHandover.key());
        QVERIFY(interpret(only(TnfWellKnown, "U", uriPayload(0x04, "a.example"))).key()
                != interpret(only(TnfWellKnown, "U", uriPayload(0x04, "b.example"))).key());
        QVERIFY(Action().key().isEmpty());
    }
};

QTEST_GUILESS_MAIN(NdefTest)
#include "ndef_test.moc"
