// SPDX-License-Identifier: GPL-3.0-or-later
#include "configs.h"

#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>

namespace configs
{

namespace
{

bool isAddress(const QString &host)
{
    static const QRegularExpression v4(QStringLiteral("^\\d{1,3}(\\.\\d{1,3}){3}$"));
    return v4.match(host).hasMatch() || host.contains(':');
}

// Endpoint = host:port, [v6]:port
Endpoint splitEndpoint(const QString &value)
{
    Endpoint e;
    e.proto = QStringLiteral("udp");
    const QString v = value.trimmed();
    if (v.startsWith('[')) {
        const int close = v.indexOf(']');
        e.host = v.mid(1, close - 1);
        e.port = v.mid(close + 2);
    } else {
        const int colon = v.lastIndexOf(':');
        e.host = v.left(colon);
        e.port = v.mid(colon + 1);
    }
    return e;
}

}

Parsed parse(const QString &text, const QString &fileName)
{
    Parsed p;
    const QString base = QFileInfo(fileName).completeBaseName();
    p.suggestedName = base;
    if (text.size() > 256 * 1024) {
        p.error = QStringLiteral("That file is too large to be a VPN configuration.");
        return p;
    }
    const QStringList lines = text.split('\n');
    const bool wireguard = text.contains(QStringLiteral("[Interface]")) && text.contains(QStringLiteral("[Peer]"));
    if (wireguard) {
        p.kind = QStringLiteral("wireguard");
        bool hasKey = false;
        for (const QString &raw : lines) {
            const QString line = raw.section('#', 0, 0).trimmed();
            const QString key = line.section('=', 0, 0).trimmed().toLower();
            const QString value = line.section('=', 1).trimmed();
            if (key == u"privatekey") {
                hasKey = !value.isEmpty();
            } else if (key == u"endpoint") {
                p.endpoints << splitEndpoint(value);
            } else if (key == u"address") {
                for (const QString &a : value.split(',')) {
                    p.addresses << a.trimmed();
                }
            } else if (key == u"preup" || key == u"postup" || key == u"predown" || key == u"postdown") {
                p.warnings << QStringLiteral("It runs commands when it connects (%1). Wild OS never runs them.").arg(line.section('=', 0, 0).trimmed());
            }
        }
        if (!hasKey) {
            p.error = QStringLiteral("This WireGuard file has no private key. Download the full configuration from your provider.");
        } else if (p.endpoints.isEmpty()) {
            p.error = QStringLiteral("This WireGuard file names no server (Endpoint).");
        }
        return p;
    }
    bool client = false;
    bool remote = false;
    QString defaultProto = QStringLiteral("udp");
    QString defaultPort = QStringLiteral("1194");
    bool inBlock = false;
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith('<')) {
            inBlock = !line.startsWith(u"</");
            continue;
        }
        if (inBlock || line.isEmpty() || line.startsWith('#') || line.startsWith(';')) {
            continue;
        }
        const QStringList w = line.split(QRegularExpression(QStringLiteral("\\s+")));
        const QString d = w.value(0).toLower();
        if (d == u"client" || (d == u"tls-client")) {
            client = true;
        } else if (d == u"proto") {
            defaultProto = w.value(1).startsWith(u"tcp") ? QStringLiteral("tcp") : QStringLiteral("udp");
        } else if (d == u"port") {
            defaultPort = w.value(1);
        } else if (d == u"remote") {
            remote = true;
            Endpoint e{w.value(1), w.value(2), w.value(3)};
            if (e.port.isEmpty()) {
                e.port = defaultPort;
            }
            p.endpoints << e;
        } else if (d == u"auth-user-pass" && w.size() == 1) {
            p.needsPassword = true;
        } else if (d == u"up" || d == u"down" || d == u"route-up" || d == u"script-security" || d == u"plugin") {
            p.warnings << QStringLiteral("It asks to run %1 when it connects. Wild OS never runs it.").arg(d);
        }
    }
    for (Endpoint &e : p.endpoints) {
        if (e.proto.isEmpty()) {
            e.proto = defaultProto;
        }
        e.proto = e.proto.startsWith(u"tcp") ? QStringLiteral("tcp") : QStringLiteral("udp");
    }
    if (client && remote) {
        p.kind = QStringLiteral("openvpn");
        return p;
    }
    p.error = QStringLiteral("This is not a WireGuard or OpenVPN client configuration.");
    return p;
}

QString pinAddresses(const QString &text, const QString &kind, const QHash<QString, QString> &resolved)
{
    QStringList out;
    for (const QString &line : text.split('\n')) {
        const QString t = line.trimmed();
        if (kind == u"wireguard" && t.section('=', 0, 0).trimmed().compare(u"Endpoint", Qt::CaseInsensitive) == 0) {
            const Endpoint e = splitEndpoint(t.section('=', 1));
            if (!isAddress(e.host) && resolved.contains(e.host)) {
                const QString ip = resolved.value(e.host);
                out << QStringLiteral("Endpoint = %1:%2").arg(ip.contains(':') ? '[' + ip + ']' : ip, e.port);
                continue;
            }
        } else if (kind == u"openvpn" && t.startsWith(u"remote ")) {
            QStringList w = t.split(QRegularExpression(QStringLiteral("\\s+")));
            if (w.size() >= 2 && !isAddress(w[1]) && resolved.contains(w[1])) {
                w[1] = resolved.value(w[1]);
                out << w.join(' ');
                continue;
            }
        }
        out << line;
    }
    return out.join('\n');
}

QString interfaceName(const QString &name)
{
    QString s;
    for (const QChar c : name) {
        if (c.isLetterOrNumber() && c.unicode() < 128) {
            s += c.toLower();
        } else if ((c == '-' || c == '_' || c == ' ') && !s.isEmpty() && !s.endsWith('-')) {
            s += '-';
        }
    }
    while (s.endsWith('-')) {
        s.chop(1);
    }
    s = "wg-" + s.left(12);
    while (s.endsWith('-')) {
        s.chop(1);
    }
    return s == u"wg" ? QStringLiteral("wg-vpn") : s;
}

}
