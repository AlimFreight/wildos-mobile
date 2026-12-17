#include "ndef.h"

#include <QCryptographicHash>
#include <QStringDecoder>
#include <QUrl>

namespace ndef {

namespace {

constexpr quint8 CF = 0x20;
constexpr quint8 SR = 0x10;
constexpr quint8 IL = 0x08;
constexpr quint8 TNF_MASK = 0x07;

// A tag holds a few kilobytes at most; anything claiming more is corrupt.
constexpr quint32 MaxPayload = 1 << 20;

const char *const UriPrefixes[] = {
    "",
    "http://www.",
    "https://www.",
    "http://",
    "https://",
    "tel:",
    "mailto:",
    "ftp://anonymous:anonymous@",
    "ftp://ftp.",
    "ftps://",
    "sftp://",
    "smb://",
    "nfs://",
    "ftp://",
    "dav://",
    "news:",
    "telnet://",
    "imap:",
    "rtsp://",
    "urn:",
    "pop:",
    "sip:",
    "sips:",
    "tftp:",
    "btspp://",
    "btl2cap://",
    "btgoep://",
    "tcpobex://",
    "irdaobex://",
    "file://",
    "urn:epc:id:",
    "urn:epc:tag:",
    "urn:epc:pat:",
    "urn:epc:raw:",
    "urn:epc:",
    "urn:nfc:",
};

// Wi-Fi Simple Configuration attribute IDs (WSC 2.0, Annex L / section 12).
constexpr quint16 WscCredential = 0x100E;
constexpr quint16 WscSsid = 0x1045;
constexpr quint16 WscNetworkKey = 0x1027;
constexpr quint16 WscAuthType = 0x1003;
constexpr quint16 WscEncryptionType = 0x100F;

constexpr quint16 AuthOpen = 0x0001;
constexpr quint16 AuthWpaPsk = 0x0002;
constexpr quint16 AuthShared = 0x0004;
constexpr quint16 AuthWpaEap = 0x0008;
constexpr quint16 AuthWpa2Eap = 0x0010;
constexpr quint16 AuthWpa2Psk = 0x0020;
constexpr quint16 EncWep = 0x0002;

quint16 be16(const QByteArray &b, qsizetype at)
{
    return quint16((quint8(b.at(at)) << 8) | quint8(b.at(at + 1)));
}

struct WscFields {
    QByteArray ssid;
    QByteArray key;
    int auth = -1;
    int enc = -1;
};

void readWsc(const QByteArray &data, WscFields &out, int depth)
{
    qsizetype at = 0;
    while (at + 4 <= data.size()) {
        const quint16 id = be16(data, at);
        const quint16 len = be16(data, at + 2);
        at += 4;
        if (at + len > data.size()) {
            return;
        }
        const QByteArray value = data.mid(at, len);
        at += len;
        switch (id) {
        case WscCredential:
            // Only the first credential: a tag for one network.
            if (depth == 0 && out.ssid.isEmpty()) {
                readWsc(value, out, depth + 1);
            }
            break;
        case WscSsid:
            if (out.ssid.isEmpty()) {
                out.ssid = value;
            }
            break;
        case WscNetworkKey:
            if (out.key.isEmpty()) {
                out.key = value;
            }
            break;
        case WscAuthType:
            if (len == 2 && out.auth < 0) {
                out.auth = be16(value, 0);
            }
            break;
        case WscEncryptionType:
            if (len == 2 && out.enc < 0) {
                out.enc = be16(value, 0);
            }
            break;
        default:
            break;
        }
    }
}

QString unescapeQr(const QString &value)
{
    QString out;
    out.reserve(value.size());
    for (qsizetype i = 0; i < value.size(); ++i) {
        if (value.at(i) == QLatin1Char('\\') && i + 1 < value.size()) {
            ++i;
        }
        out += value.at(i);
    }
    return out;
}

// vCard values escape commas, semicolons and newlines (RFC 6350 3.4).
QString unescapeVCard(const QString &value)
{
    QString out;
    out.reserve(value.size());
    for (qsizetype i = 0; i < value.size(); ++i) {
        const QChar c = value.at(i);
        if (c == QLatin1Char('\\') && i + 1 < value.size()) {
            const QChar n = value.at(++i);
            out += (n == QLatin1Char('n') || n == QLatin1Char('N')) ? QLatin1Char('\n') : n;
        } else {
            out += c;
        }
    }
    return out;
}

QString beforeQuery(const QString &s)
{
    const qsizetype q = s.indexOf(QLatin1Char('?'));
    return QUrl::fromPercentEncoding((q < 0 ? s : s.left(q)).toUtf8()).trimmed();
}

QString hashOf(const QString &s)
{
    return QString::fromLatin1(QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Sha256).toHex().left(16));
}

Action textAction(const QString &text)
{
    Action a;
    const QString t = text.trimmed();
    if (t.isEmpty()) {
        return a;
    }
    if (t.startsWith(QLatin1String("WIFI:"), Qt::CaseInsensitive)) {
        const Wifi w = wifiFromQrString(t);
        if (!w.ssid.isEmpty()) {
            a.kind = Kind::Wifi;
            a.wifi = w;
            return a;
        }
    }
    a.kind = Kind::Text;
    a.text = text;
    return a;
}

} // namespace

QList<Record> parseMessage(const QByteArray &data)
{
    QList<Record> out;
    qsizetype at = 0;
    bool chunking = false;
    Record chunked;
    while (at < data.size()) {
        const quint8 header = quint8(data.at(at++));
        const quint8 tnf = header & TNF_MASK;
        if (at >= data.size()) {
            break;
        }
        const quint8 typeLen = quint8(data.at(at++));
        quint32 payloadLen = 0;
        if (header & SR) {
            if (at + 1 > data.size()) {
                break;
            }
            payloadLen = quint8(data.at(at++));
        } else {
            if (at + 4 > data.size()) {
                break;
            }
            payloadLen = (quint32(quint8(data.at(at))) << 24) | (quint32(quint8(data.at(at + 1))) << 16)
                | (quint32(quint8(data.at(at + 2))) << 8) | quint32(quint8(data.at(at + 3)));
            at += 4;
        }
        quint8 idLen = 0;
        if (header & IL) {
            if (at + 1 > data.size()) {
                break;
            }
            idLen = quint8(data.at(at++));
        }
        if (payloadLen > MaxPayload || at + typeLen + idLen + qsizetype(payloadLen) > data.size()) {
            break;
        }
        Record r;
        r.tnf = tnf;
        r.type = data.mid(at, typeLen);
        at += typeLen;
        r.id = data.mid(at, idLen);
        at += idLen;
        r.payload = data.mid(at, payloadLen);
        at += payloadLen;

        if (chunking) {
            // Middle and last chunks carry no type of their own.
            if (tnf != TnfUnchanged) {
                break;
            }
            chunked.payload += r.payload;
            if (chunked.payload.size() > qsizetype(MaxPayload)) {
                break;
            }
            if (!(header & CF)) {
                out << chunked;
                chunking = false;
            }
            continue;
        }
        if (tnf == TnfUnchanged) {
            break;
        }
        if (header & CF) {
            chunked = r;
            chunking = true;
            continue;
        }
        out << r;
    }
    return out;
}

QString uriFromPayload(const QByteArray &payload)
{
    if (payload.isEmpty()) {
        return {};
    }
    const quint8 code = quint8(payload.at(0));
    const QString rest = QString::fromUtf8(payload.mid(1));
    if (code >= sizeof UriPrefixes / sizeof UriPrefixes[0]) {
        return rest;
    }
    return QString::fromLatin1(UriPrefixes[code]) + rest;
}

QString textFromPayload(const QByteArray &payload)
{
    if (payload.isEmpty()) {
        return {};
    }
    const quint8 status = quint8(payload.at(0));
    const int langLen = status & 0x3F;
    if (1 + langLen > payload.size()) {
        return {};
    }
    const QByteArray body = payload.mid(1 + langLen);
    if (status & 0x80) {
        // UTF-16 with or without a byte order mark; big-endian without one.
        QStringDecoder decoder(body.startsWith("\xFF\xFE") ? QStringDecoder::Utf16LE : QStringDecoder::Utf16BE,
                               QStringDecoder::Flag::Stateless);
        QString s = decoder(body);
        if (s.startsWith(QChar(0xFEFF))) {
            s.remove(0, 1);
        }
        return s;
    }
    return QString::fromUtf8(body);
}

Wifi wifiFromWsc(const QByteArray &wsc)
{
    WscFields f;
    readWsc(wsc, f, 0);
    Wifi w;
    w.ssid = QString::fromUtf8(f.ssid);
    w.key = QString::fromUtf8(f.key);
    if (w.ssid.isEmpty()) {
        return w;
    }
    const int auth = f.auth;
    const bool psk = auth >= 0 && (auth & (AuthWpaPsk | AuthWpa2Psk));
    const bool eap = auth >= 0 && (auth & (AuthWpaEap | AuthWpa2Eap)) && !psk;
    const bool wep = (auth >= 0 && (auth & AuthShared) && !psk) || (f.enc >= 0 && f.enc == EncWep);
    if (eap || wep) {
        w.supported = false;
    } else if (auth == AuthOpen || (auth < 0 && w.key.isEmpty())) {
        w.open = true;
        w.key.clear();
        w.supported = true;
    } else if (psk || (auth < 0 && !w.key.isEmpty())) {
        // A WPA passphrase is 8 to 63 characters, or 64 hex digits.
        w.supported = w.key.size() >= 8 && w.key.size() <= 64;
    }
    return w;
}

Wifi wifiFromQrString(const QString &text)
{
    Wifi w;
    if (!text.startsWith(QLatin1String("WIFI:"), Qt::CaseInsensitive)) {
        return w;
    }
    QString type;
    bool sawKey = false;
    // Fields end at an unescaped semicolon.
    QString field;
    auto take = [&](const QString &f) {
        const qsizetype colon = f.indexOf(QLatin1Char(':'));
        if (colon <= 0) {
            return;
        }
        const QString name = f.left(colon).toUpper();
        const QString value = unescapeQr(f.mid(colon + 1));
        if (name == QLatin1String("S")) {
            w.ssid = value;
        } else if (name == QLatin1String("P")) {
            w.key = value;
            sawKey = true;
        } else if (name == QLatin1String("T")) {
            type = value.toUpper();
        } else if (name == QLatin1String("H")) {
            w.hidden = value.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0;
        }
    };
    const QString body = text.mid(5);
    for (qsizetype i = 0; i < body.size(); ++i) {
        const QChar c = body.at(i);
        if (c == QLatin1Char('\\') && i + 1 < body.size()) {
            field += c;
            field += body.at(++i);
        } else if (c == QLatin1Char(';')) {
            take(field);
            field.clear();
        } else {
            field += c;
        }
    }
    take(field);
    if (w.ssid.isEmpty()) {
        return w;
    }
    if (type == QLatin1String("NOPASS") || (type.isEmpty() && (!sawKey || w.key.isEmpty()))) {
        w.open = true;
        w.key.clear();
        w.supported = true;
    } else if (type == QLatin1String("WPA") || type == QLatin1String("SAE") || type.isEmpty()) {
        w.supported = w.key.size() >= 8 && w.key.size() <= 64;
    }
    return w;
}

Contact contactFromVCard(const QString &vcard)
{
    Contact c;
    QString text = vcard;
    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    // Folded lines continue with a space or tab (RFC 6350 3.2).
    text.replace(QLatin1String("\n "), QString());
    text.replace(QLatin1String("\n\t"), QString());
    QString structured;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        const qsizetype colon = line.indexOf(QLatin1Char(':'));
        if (colon <= 0) {
            continue;
        }
        QString name = line.left(colon);
        const QString value = line.mid(colon + 1).trimmed();
        const qsizetype semi = name.indexOf(QLatin1Char(';'));
        if (semi >= 0) {
            name.truncate(semi);
        }
        const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
        if (dot >= 0) {
            name = name.mid(dot + 1);
        }
        name = name.toUpper();
        if (name == QLatin1String("FN") && c.name.isEmpty()) {
            c.name = unescapeVCard(value);
        } else if (name == QLatin1String("N") && structured.isEmpty()) {
            structured = value;
        } else if (name == QLatin1String("TEL") && c.phone.isEmpty()) {
            QString v = value;
            if (v.startsWith(QLatin1String("tel:"), Qt::CaseInsensitive)) {
                v = beforeQuery(v.mid(4));
            }
            c.phone = unescapeVCard(v);
        } else if (name == QLatin1String("EMAIL") && c.email.isEmpty()) {
            c.email = unescapeVCard(value);
        }
    }
    if (c.name.isEmpty() && !structured.isEmpty()) {
        // N is family;given;additional;prefix;suffix.
        const QStringList parts = structured.split(QLatin1Char(';'));
        QStringList shown;
        if (parts.size() > 1 && !parts.at(1).isEmpty()) {
            shown << unescapeVCard(parts.at(1));
        }
        if (!parts.at(0).isEmpty()) {
            shown << unescapeVCard(parts.at(0));
        }
        c.name = shown.join(QLatin1Char(' '));
    }
    return c;
}

QString Action::key() const
{
    switch (kind) {
    case Kind::None:
        return {};
    case Kind::Wifi:
        return QStringLiteral("wifi:") + hashOf(wifi.ssid + QLatin1Char('\n') + wifi.key);
    case Kind::Contact:
        return QStringLiteral("contact:") + hashOf(vcard);
    case Kind::Text:
        return QStringLiteral("text:") + hashOf(text);
    default:
        return QStringLiteral("uri:") + hashOf(uri);
    }
}

Action fromUri(const QString &uri)
{
    Action a;
    const QString u = uri.trimmed();
    const qsizetype colon = u.indexOf(QLatin1Char(':'));
    if (colon <= 0) {
        return textAction(u);
    }
    const QString scheme = u.left(colon).toLower();
    const QString rest = u.mid(colon + 1);
    a.uri = u;
    if (scheme == QLatin1String("http") || scheme == QLatin1String("https")) {
        if (QUrl(u).host().isEmpty()) {
            return textAction(u);
        }
        a.kind = Kind::Web;
    } else if (scheme == QLatin1String("tel")) {
        a.kind = Kind::Phone;
        a.text = beforeQuery(rest);
    } else if (scheme == QLatin1String("sms") || scheme == QLatin1String("smsto")) {
        a.kind = Kind::Sms;
        a.text = beforeQuery(rest);
    } else if (scheme == QLatin1String("mailto")) {
        a.kind = Kind::Mail;
        a.text = beforeQuery(rest);
    } else if (scheme == QLatin1String("geo")) {
        a.kind = Kind::Geo;
        a.text = beforeQuery(rest);
    } else if (scheme == QLatin1String("wifi")) {
        return textAction(u);
    } else {
        // file:, javascript:, intent: and the rest: shown, never opened.
        return textAction(u);
    }
    if ((a.kind == Kind::Phone || a.kind == Kind::Sms || a.kind == Kind::Mail) && a.text.isEmpty()) {
        return textAction(u);
    }
    return a;
}

Action interpretRecord(const Record &r)
{
    if (r.tnf == TnfWellKnown) {
        if (r.type == "U") {
            return fromUri(uriFromPayload(r.payload));
        }
        if (r.type == "T") {
            return textAction(textFromPayload(r.payload));
        }
        if (r.type == "Sp") {
            // A smart poster: a URI record and optional titles inside.
            QString uri, title;
            for (const Record &inner : parseMessage(r.payload)) {
                if (inner.tnf != TnfWellKnown) {
                    continue;
                }
                if (inner.type == "U" && uri.isEmpty()) {
                    uri = uriFromPayload(inner.payload);
                } else if (inner.type == "T" && title.isEmpty()) {
                    title = textFromPayload(inner.payload).trimmed();
                }
            }
            if (uri.isEmpty()) {
                return {};
            }
            Action a = fromUri(uri);
            if (a.kind != Kind::Text) {
                a.title = title;
            }
            return a;
        }
        return {};
    }
    if (r.tnf == TnfMedia) {
        const QByteArray type = r.type.toLower().trimmed();
        if (type == "application/vnd.wfa.wsc") {
            Action a;
            a.wifi = wifiFromWsc(r.payload);
            if (!a.wifi.ssid.isEmpty()) {
                a.kind = Kind::Wifi;
            }
            return a;
        }
        if (type == "text/vcard" || type == "text/x-vcard" || type == "text/directory") {
            Action a;
            a.vcard = QString::fromUtf8(r.payload);
            a.contact = contactFromVCard(a.vcard);
            if (!a.contact.name.isEmpty() || !a.contact.phone.isEmpty() || !a.contact.email.isEmpty()) {
                a.kind = Kind::Contact;
            }
            return a;
        }
        if (type == "text/plain" || type.startsWith("text/plain;")) {
            return textAction(QString::fromUtf8(r.payload));
        }
        return {};
    }
    if (r.tnf == TnfAbsoluteUri) {
        return fromUri(QString::fromUtf8(r.type));
    }
    return {};
}

Action interpret(const QByteArray &message)
{
    for (const Record &r : parseMessage(message)) {
        const Action a = interpretRecord(r);
        if (a.kind != Kind::None) {
            return a;
        }
    }
    return {};
}

} // namespace ndef
