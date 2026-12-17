#include "vcard.h"

#include <QDateTime>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace vcard
{

namespace
{

struct Line {
    QString group;
    QString name;                     // upper case
    QHash<QString, QStringList> params; // upper-case keys
    QString value;                    // still escaped
};

QStringList unfold(const QString &text)
{
    QStringList out;
    const QStringList raw = text.split(QRegularExpression(QStringLiteral("\r\n|\n|\r")));
    for (const QString &l : raw) {
        if ((l.startsWith(u' ') || l.startsWith(u'\t')) && !out.isEmpty()) {
            out.last() += l.mid(1);
        } else if (!l.isEmpty()) {
            out << l;
        }
    }
    // vCard 2.1 quoted-printable soft breaks end a line with '='.
    for (int i = 0; i + 1 < out.size(); ++i) {
        if (out.at(i).contains(QLatin1String("QUOTED-PRINTABLE"), Qt::CaseInsensitive) && out.at(i).endsWith(u'=')) {
            out[i].chop(1);
            out[i] += out.takeAt(i + 1);
            --i;
        }
    }
    return out;
}

// Splits on sep where it is not escaped with a backslash or inside quotes.
QStringList splitUnescaped(const QString &s, QChar sep, bool quotes = false)
{
    QStringList parts;
    QString cur;
    bool inQuote = false;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (c == u'\\' && i + 1 < s.size()) {
            cur += c;
            cur += s.at(++i);
        } else if (quotes && c == u'"') {
            inQuote = !inQuote;
            cur += c;
        } else if (c == sep && !inQuote) {
            parts << cur;
            cur.clear();
        } else {
            cur += c;
        }
    }
    parts << cur;
    return parts;
}

QString unescape(const QString &s)
{
    QString out;
    out.reserve(s.size());
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (c == u'\\' && i + 1 < s.size()) {
            const QChar n = s.at(++i);
            out += (n == u'n' || n == u'N') ? QChar(u'\n') : n;
        } else {
            out += c;
        }
    }
    return out;
}

QString escape(const QString &s)
{
    QString out;
    for (const QChar c : s) {
        if (c == u'\\' || c == u',' || c == u';') {
            out += u'\\';
            out += c;
        } else if (c == u'\n') {
            out += QLatin1String("\\n");
        } else if (c != u'\r') {
            out += c;
        }
    }
    return out;
}

QByteArray decodeQuotedPrintable(const QByteArray &in)
{
    QByteArray out;
    for (int i = 0; i < in.size(); ++i) {
        if (in.at(i) == '=' && i + 2 < in.size()) {
            bool ok = false;
            const int v = in.mid(i + 1, 2).toInt(&ok, 16);
            if (ok) {
                out += char(v);
                i += 2;
                continue;
            }
        }
        out += in.at(i);
    }
    return out;
}

Line parseLine(const QString &raw)
{
    Line l;
    const QStringList head = splitUnescaped(raw, u':', true);
    if (head.size() < 2) {
        return l;
    }
    const QString left = head.first();
    l.value = raw.mid(left.size() + 1);
    const QStringList params = splitUnescaped(left, u';', true);
    QString name = params.first();
    const int dot = name.indexOf(u'.');
    if (dot > 0) {
        l.group = name.left(dot).toLower();
        name = name.mid(dot + 1);
    }
    l.name = name.toUpper();
    for (int i = 1; i < params.size(); ++i) {
        const QString p = params.at(i);
        const int eq = p.indexOf(u'=');
        QString key = eq < 0 ? QStringLiteral("TYPE") : p.left(eq).toUpper();
        QString value = eq < 0 ? p : p.mid(eq + 1);
        value.remove(u'"');
        for (const QString &v : value.split(u',')) {
            l.params[key] << v.trimmed().toLower();
        }
    }
    if (l.params.value("ENCODING").contains("quoted-printable")) {
        const QString charset = l.params.value("CHARSET").value(0, "utf-8");
        const QByteArray bytes = decodeQuotedPrintable(l.value.toLatin1());
        l.value = charset == u"utf-8" ? QString::fromUtf8(bytes) : QString::fromLatin1(bytes);
    }
    return l;
}

// Android and iOS words for a number's or address's kind.
QString labelFor(const QStringList &types, const QString &abLabel, bool phone)
{
    if (!abLabel.isEmpty()) {
        QString t = abLabel;
        // Apple's built-in labels look like _$!<Mobile>!$_.
        static const QRegularExpression apple(QStringLiteral("^_\\$!<(.*)>!\\$_$"));
        const auto m = apple.match(t);
        if (m.hasMatch()) {
            t = m.captured(1);
        }
        return t.toLower();
    }
    if (phone) {
        if (types.contains("cell")) return QStringLiteral("mobile");
        if (types.contains("fax")) return QStringLiteral("fax");
        if (types.contains("pager")) return QStringLiteral("pager");
    }
    if (types.contains("work")) return QStringLiteral("work");
    if (types.contains("home")) return QStringLiteral("home");
    if (phone && (types.contains("main") || types.contains("pref"))) return QStringLiteral("main");
    return phone ? QStringLiteral("mobile") : QStringLiteral("other");
}

QString typesFor(const QString &label, bool phone)
{
    const QString l = label.toLower();
    if (phone) {
        if (l == u"mobile") return QStringLiteral("CELL");
        if (l == u"home") return QStringLiteral("HOME,VOICE");
        if (l == u"work") return QStringLiteral("WORK,VOICE");
        if (l == u"main") return QStringLiteral("MAIN");
        if (l == u"fax") return QStringLiteral("FAX");
        if (l == u"pager") return QStringLiteral("PAGER");
        return QStringLiteral("VOICE");
    }
    if (l == u"home") return QStringLiteral("HOME");
    if (l == u"work") return QStringLiteral("WORK");
    return {};
}

QString normaliseBirthday(const QString &v)
{
    static const QRegularExpression full(QStringLiteral("^(\\d{4})-?(\\d{2})-?(\\d{2})"));
    static const QRegularExpression noYear(QStringLiteral("^--(\\d{2})-?(\\d{2})"));
    if (const auto m = full.match(v); m.hasMatch()) {
        // Apple writes 1604 for "no year".
        if (m.captured(1) == u"1604") {
            return QStringLiteral("--%1-%2").arg(m.captured(2), m.captured(3));
        }
        return QStringLiteral("%1-%2-%3").arg(m.captured(1), m.captured(2), m.captured(3));
    }
    if (const auto m = noYear.match(v); m.hasMatch()) {
        return QStringLiteral("--%1-%2").arg(m.captured(1), m.captured(2));
    }
    return {};
}

void fold(QString &out, const QString &line)
{
    // 75 octets per line; never split a UTF-8 sequence.
    const QByteArray bytes = line.toUtf8();
    int start = 0;
    bool first = true;
    while (start < bytes.size()) {
        int len = first ? 75 : 74;
        if (start + len < bytes.size()) {
            while (len > 0 && (uchar(bytes.at(start + len)) & 0xC0) == 0x80) {
                --len;
            }
        } else {
            len = bytes.size() - start;
        }
        if (!first) {
            out += u' ';
        }
        out += QString::fromUtf8(bytes.mid(start, len));
        out += QLatin1String("\r\n");
        start += len;
        first = false;
    }
}

const QSet<QString> &managed()
{
    static const QSet<QString> names = {"BEGIN", "END", "VERSION", "UID", "FN", "N", "NICKNAME", "ORG", "TITLE",
                                        "NOTE", "BDAY", "TEL", "EMAIL", "ADR", "PHOTO", "CATEGORIES",
                                        "X-WILDOS-STARRED", "REV", "PRODID", "X-ABLABEL"};
    return names;
}

} // namespace

QStringList split(const QString &text)
{
    QStringList cards;
    QString cur;
    bool in = false;
    for (const QString &l : text.split(QRegularExpression(QStringLiteral("\r\n|\n|\r")))) {
        const QString t = l.trimmed();
        if (t.compare(QLatin1String("BEGIN:VCARD"), Qt::CaseInsensitive) == 0) {
            in = true;
            cur.clear();
        }
        if (in) {
            cur += l + QLatin1String("\r\n");
        }
        if (in && t.compare(QLatin1String("END:VCARD"), Qt::CaseInsensitive) == 0) {
            cards << cur;
            in = false;
        }
    }
    return cards;
}

QVariantMap parse(const QString &card, QByteArray *photo)
{
    QVariantMap c;
    QVariantList numbers, emails, addresses;
    QStringList groups;
    QHash<QString, QString> abLabels;
    QList<Line> lines;
    for (const QString &raw : unfold(card)) {
        Line l = parseLine(raw);
        if (l.name == u"X-ABLABEL" && !l.group.isEmpty()) {
            abLabels.insert(l.group, unescape(l.value));
        }
        lines << l;
    }
    for (const Line &l : std::as_const(lines)) {
        const QStringList types = l.params.value("TYPE");
        const QString ab = l.group.isEmpty() ? QString() : abLabels.value(l.group);
        if (l.name == u"UID") {
            c["uid"] = unescape(l.value).trimmed();
        } else if (l.name == u"FN") {
            c["name"] = unescape(l.value).trimmed();
        } else if (l.name == u"N") {
            const QStringList p = splitUnescaped(l.value, u';');
            c["family"] = unescape(p.value(0)).trimmed();
            QString given = unescape(p.value(1)).trimmed();
            const QString middle = unescape(p.value(2)).trimmed();
            if (!middle.isEmpty()) {
                given += u' ' + middle;
            }
            c["given"] = given.trimmed();
            c["prefix"] = unescape(p.value(3)).trimmed();
            c["suffix"] = unescape(p.value(4)).trimmed();
        } else if (l.name == u"NICKNAME") {
            c["nickname"] = unescape(splitUnescaped(l.value, u',').value(0)).trimmed();
        } else if (l.name == u"ORG") {
            c["org"] = unescape(splitUnescaped(l.value, u';').value(0)).trimmed();
        } else if (l.name == u"TITLE") {
            c["title"] = unescape(l.value).trimmed();
        } else if (l.name == u"NOTE") {
            c["note"] = unescape(l.value);
        } else if (l.name == u"BDAY") {
            const QString b = normaliseBirthday(unescape(l.value).trimmed());
            if (!b.isEmpty()) {
                c["birthday"] = b;
            }
        } else if (l.name == u"TEL") {
            QString v = unescape(l.value).trimmed();
            if (v.startsWith(QLatin1String("tel:"), Qt::CaseInsensitive)) {
                v = v.mid(4);
            }
            if (!v.isEmpty()) {
                numbers << QVariantMap{{"label", labelFor(types, ab, true)}, {"value", v}};
            }
        } else if (l.name == u"EMAIL") {
            const QString v = unescape(l.value).trimmed();
            if (!v.isEmpty()) {
                emails << QVariantMap{{"label", labelFor(types, ab, false)}, {"value", v}};
            }
        } else if (l.name == u"ADR") {
            QStringList parts;
            for (const QString &p : splitUnescaped(l.value, u';')) {
                const QString t = unescape(p).trimmed();
                if (!t.isEmpty()) {
                    parts << t;
                }
            }
            if (!parts.isEmpty()) {
                addresses << QVariantMap{{"label", labelFor(types, ab, false)}, {"value", parts.join(QLatin1String(", "))}};
            }
        } else if (l.name == u"CATEGORIES") {
            for (const QString &g : splitUnescaped(l.value, u',')) {
                const QString t = unescape(g).trimmed();
                if (!t.isEmpty() && !groups.contains(t)) {
                    groups << t;
                }
            }
        } else if (l.name == u"X-WILDOS-STARRED") {
            c["starred"] = l.value.trimmed().compare(QLatin1String("TRUE"), Qt::CaseInsensitive) == 0
                           || l.value.trimmed() == u"1";
        } else if (l.name == u"PHOTO" && photo) {
            const QString v = l.value.trimmed();
            if (v.startsWith(QLatin1String("data:"), Qt::CaseInsensitive)) {
                const int comma = v.indexOf(u',');
                if (comma > 0 && v.left(comma).contains(QLatin1String("base64"), Qt::CaseInsensitive)) {
                    *photo = QByteArray::fromBase64(v.mid(comma + 1).toLatin1());
                }
            } else if (l.params.value("ENCODING").contains("b") || l.params.value("ENCODING").contains("base64")) {
                *photo = QByteArray::fromBase64(v.toLatin1());
            }
        }
    }
    // Google marks starred contacts with a "starred" category.
    for (int i = groups.size() - 1; i >= 0; --i) {
        if (groups.at(i).compare(QLatin1String("starred"), Qt::CaseInsensitive) == 0) {
            c["starred"] = true;
            groups.removeAt(i);
        }
    }
    c["numbers"] = numbers;
    c["emails"] = emails;
    c["addresses"] = addresses;
    c["groups"] = groups;
    if (!c.contains("starred")) {
        c["starred"] = false;
    }
    if (c.value("name").toString().isEmpty()) {
        c["name"] = displayName(c);
    }
    return c;
}

QString displayName(const QVariantMap &c)
{
    const QString fn = c.value("name").toString().trimmed();
    if (!fn.isEmpty()) {
        return fn;
    }
    const QString full = (c.value("given").toString() + u' ' + c.value("family").toString()).trimmed();
    if (!full.isEmpty()) {
        return full;
    }
    if (!c.value("nickname").toString().isEmpty()) {
        return c.value("nickname").toString();
    }
    if (!c.value("org").toString().isEmpty()) {
        return c.value("org").toString();
    }
    for (const char *k : {"emails", "numbers"}) {
        const QVariantList l = c.value(k).toList();
        if (!l.isEmpty()) {
            return l.first().toMap().value("value").toString();
        }
    }
    return {};
}

QString write(const QVariantMap &c, const QByteArray &photo, const QString &previous)
{
    QString out;
    fold(out, QStringLiteral("BEGIN:VCARD"));
    fold(out, QStringLiteral("VERSION:3.0"));
    fold(out, QStringLiteral("PRODID:-//Wild OS//Contacts//EN"));
    fold(out, QStringLiteral("UID:") + escape(c.value("uid").toString()));
    fold(out, QStringLiteral("FN:") + escape(displayName(c)));
    fold(out, QStringLiteral("N:%1;%2;;%3;%4")
                  .arg(escape(c.value("family").toString()), escape(c.value("given").toString()),
                       escape(c.value("prefix").toString()), escape(c.value("suffix").toString())));
    auto simple = [&](const char *key, const char *prop) {
        const QString v = c.value(key).toString();
        if (!v.isEmpty()) {
            fold(out, QLatin1String(prop) + u':' + escape(v));
        }
    };
    simple("nickname", "NICKNAME");
    simple("org", "ORG");
    simple("title", "TITLE");
    simple("note", "NOTE");
    const QString bday = c.value("birthday").toString();
    if (bday.startsWith(QLatin1String("--"))) {
        fold(out, QStringLiteral("BDAY:") + bday);
    } else if (!bday.isEmpty()) {
        fold(out, QStringLiteral("BDAY;VALUE=date:") + bday);
    }
    int item = 0;
    auto entries = [&](const char *key, const char *prop, bool phone) {
        for (const QVariant &v : c.value(key).toList()) {
            const QVariantMap e = v.toMap();
            const QString value = e.value("value").toString().trimmed();
            if (value.isEmpty()) {
                continue;
            }
            const QString label = e.value("label").toString();
            QString types = typesFor(label, phone);
            const bool custom = !label.isEmpty() && types.isEmpty() && label != u"other";
            QString head = QLatin1String(prop);
            if (!types.isEmpty()) {
                head += QStringLiteral(";TYPE=") + types;
            }
            QString val = QLatin1String(prop) == QLatin1String("ADR") ? QStringLiteral(";;") + escape(value) + QStringLiteral(";;;;")
                                                                     : escape(value);
            if (custom || (phone && types == u"VOICE" && label != u"other")) {
                ++item;
                const QString g = QStringLiteral("item%1.").arg(item);
                fold(out, g + head + u':' + val);
                fold(out, g + QStringLiteral("X-ABLabel:") + escape(label));
            } else {
                fold(out, head + u':' + val);
            }
        }
    };
    entries("numbers", "TEL", true);
    entries("emails", "EMAIL", false);
    entries("addresses", "ADR", false);
    QStringList cats;
    for (const QString &g : c.value("groups").toStringList()) {
        cats << escape(g);
    }
    if (!cats.isEmpty()) {
        fold(out, QStringLiteral("CATEGORIES:") + cats.join(u','));
    }
    if (c.value("starred").toBool()) {
        fold(out, QStringLiteral("X-WILDOS-STARRED:TRUE"));
    }
    if (!photo.isEmpty()) {
        const bool png = photo.startsWith("\x89PNG");
        fold(out, QStringLiteral("PHOTO;ENCODING=b;TYPE=%1:").arg(png ? "PNG" : "JPEG") + QString::fromLatin1(photo.toBase64()));
    }
    // Everything the previous card had that this store does not manage,
    // except item labels that belonged to numbers rewritten above.
    if (!previous.isEmpty()) {
        QSet<QString> managedGroups;
        QList<QPair<Line, QString>> rest;
        for (const QString &raw : unfold(previous)) {
            const Line l = parseLine(raw);
            if (l.name.isEmpty()) {
                continue;
            }
            if (managed().contains(l.name)) {
                if (!l.group.isEmpty()) {
                    managedGroups.insert(l.group);
                }
                continue;
            }
            rest << qMakePair(l, raw);
        }
        for (const auto &[l, raw] : std::as_const(rest)) {
            if (!l.group.isEmpty() && managedGroups.contains(l.group)) {
                continue;
            }
            fold(out, raw);
        }
    }
    fold(out, QStringLiteral("REV:") + QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'")));
    fold(out, QStringLiteral("END:VCARD"));
    return out;
}

}
