// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Standard VPN configuration files from any provider (Mullvad, Proton,
// IVPN, a home server): WireGuard's wg-quick format and OpenVPN's .ovpn.
// NetworkManager does the real import; this reads enough to show the
// person what they are adding, refuses what NetworkManager would silently
// drop, and pins server names to addresses so the kill switch can let
// exactly those through.

#include <QString>
#include <QStringList>

namespace configs
{

struct Endpoint
{
    QString host; // as written
    QString port;
    QString proto; // udp or tcp
};

struct Parsed
{
    QString kind; // wireguard, openvpn, or empty when not a VPN configuration
    QString suggestedName;
    QList<Endpoint> endpoints;
    QStringList addresses;   // WireGuard Address
    QStringList warnings;    // plain sentences about what will not carry over
    QString error;
    bool needsPassword = false; // OpenVPN auth-user-pass with no file
};

Parsed parse(const QString &text, const QString &fileName = QString());

// Writes each endpoint's host as the address it resolves to now (given in
// resolved, host to address). Unchanged when nothing needs resolving.
QString pinAddresses(const QString &text, const QString &kind, const QHash<QString, QString> &resolved);

// A short name NetworkManager accepts as an interface name for WireGuard
// (at most 15 characters of letters, digits, dash and underscore).
QString interfaceName(const QString &name);

}
