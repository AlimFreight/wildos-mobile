// NDEF messages as neard hands them over (the whole message, raw), and what
// a tag means to the person holding it: a link, a number to call, a Wi-Fi
// network, a contact or some text. No D-Bus and no I/O, so tests can feed
// it bytes.
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

namespace ndef {

// Type Name Format, NFC Forum NDEF 1.0 section 3.2.6.
enum Tnf : quint8 {
    TnfEmpty = 0,
    TnfWellKnown = 1,
    TnfMedia = 2,
    TnfAbsoluteUri = 3,
    TnfExternal = 4,
    TnfUnknown = 5,
    TnfUnchanged = 6,
};

struct Record {
    quint8 tnf = TnfEmpty;
    QByteArray type;
    QByteArray id;
    QByteArray payload;
};

// Chunked records come back joined. Parsing stops at the first record that
// runs past the end, keeping what came before it.
QList<Record> parseMessage(const QByteArray &data);

// The URI record's payload: the abbreviation byte, then the rest in UTF-8.
QString uriFromPayload(const QByteArray &payload);
// The text record's payload: status byte, language code, then UTF-8 or
// UTF-16 text.
QString textFromPayload(const QByteArray &payload);

struct Wifi {
    QString ssid;
    QString key;
    bool open = false;
    // WPA-Enterprise and WEP need more than a tag carries, or are not worth
    // joining; the network is shown but not offered.
    bool supported = false;
    bool hidden = false;
};

// Wi-Fi Simple Configuration credentials (application/vnd.wfa.wsc).
Wifi wifiFromWsc(const QByteArray &wsc);
// The WIFI:T:WPA;S:name;P:password;; form QR codes use, which some tags
// carry as text or a URI.
Wifi wifiFromQrString(const QString &text);

struct Contact {
    QString name;
    QString phone;
    QString email;
};

Contact contactFromVCard(const QString &vcard);

enum class Kind { None, Web, Phone, Sms, Mail, Geo, Text, Wifi, Contact };

struct Action {
    Kind kind = Kind::None;
    // The link for Web, Phone, Sms, Mail and Geo.
    QString uri;
    // Text for Text; the number or address for Phone, Sms and Mail.
    QString text;
    // A smart poster's title.
    QString title;
    Wifi wifi;
    Contact contact;
    QString vcard;

    // The same tag read twice (neard calls once per matching record, and
    // again through the handover agent for Wi-Fi) gives the same key.
    QString key() const;
};

// What the first record that means something asks for, as Android's tag
// dispatch picks the first record.
Action interpret(const QByteArray &message);
Action interpretRecord(const Record &record);
// A link by its scheme: web, call, text, mail, map; anything else is only
// shown, never opened.
Action fromUri(const QString &uri);

} // namespace ndef
