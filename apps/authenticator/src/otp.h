// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// One account, kept as the Aegis vault entry object it came from so that
// fields this app does not show (icons, notes, groups) survive a round trip
// through it and back to Aegis.

#include <QJsonObject>
#include <QString>

#include <optional>

namespace otp
{

struct Entry
{
    QJsonObject json;

    QString uuid() const { return json.value("uuid").toString(); }
    QString type() const { return json.value("type").toString(); } // totp, hotp, steam
    QString name() const { return json.value("name").toString(); }
    QString issuer() const { return json.value("issuer").toString(); }
    QJsonObject info() const { return json.value("info").toObject(); }
    QString secret() const { return info().value("secret").toString(); }
    QString algorithm() const { return info().value("algo").toString("SHA1"); }
    int digits() const { return info().value("digits").toInt(6); }
    int period() const { return info().value("period").toInt(30); }
    qint64 counter() const { return qint64(info().value("counter").toDouble(0)); }

    void setName(const QString &v) { json["name"] = v; }
    void setIssuer(const QString &v) { json["issuer"] = v; }
    void setCounter(qint64 v);

    // Checks the fields this app relies on; the message says what is wrong.
    QString problem() const;
};

// A new entry with a fresh UUID. secret is Base32.
Entry make(const QString &type, const QString &name, const QString &issuer, const QString &secret,
           const QString &algorithm = "SHA1", int digits = 6, int period = 30, qint64 counter = 0);

// The code for TOTP and Steam at the given time, or for HOTP at its counter.
std::optional<QString> code(const Entry &e, qint64 unixSeconds);

QString base32Encode(QByteArrayView bytes);
// Accepts lower case, spaces and missing padding, as people type them.
std::optional<QByteArray> base32Decode(const QString &text);
QString normaliseSecret(const QString &text);

// otpauth://totp/Issuer:name?secret=...&issuer=... (Key URI format).
std::optional<Entry> fromUri(const QString &uri, QString *error = nullptr);
QString toUri(const Entry &e);

}
