// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The vault, in Aegis' format (docs/vault.md in the Aegis repository): a
// JSON file whose "db" is the AES-256-GCM sealed list of entries, under a
// random master key that each "slot" in the header holds wrapped by one
// credential. The file on the phone and every export are such vaults, so an
// Aegis user can bring theirs here and take it back.

#include "crypto.h"
#include "otp.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>

#include <optional>

namespace vault
{

struct Content
{
    QList<otp::Entry> entries;
    QJsonArray groups;
    QJsonObject extra; // anything else in the content object, kept as it was

    QJsonObject toJson() const;
    static std::optional<Content> fromJson(const QJsonObject &db, QString *error);
};

// A vault file read but not yet unlocked.
struct File
{
    bool encrypted = false;
    QJsonArray keySlots;
    QJsonObject params;
    QByteArray sealedDb;  // when encrypted
    QJsonObject plainDb;  // when not

    static std::optional<File> parse(const QByteArray &bytes, QString *error);
    bool hasPasswordSlot() const;
};

// Slot types from the Aegis format.
enum SlotType { Raw = 0, Password = 1, Biometric = 2 };

// Tries the password on every password slot. Takes about a third of a
// second per slot on a phone (scrypt, 32 MB): call it off the GUI thread.
std::optional<crypto::SecureBytes> unwrapWithPassword(const File &file, const QString &password);
// For a raw or keystore-backed slot whose wrapping key the caller has.
std::optional<crypto::SecureBytes> unwrapWithKey(const File &file, const QString &slotUuid,
                                                 const crypto::SecureBytes &wrappingKey);

std::optional<Content> open(const File &file, const crypto::SecureBytes &masterKey, QString *error);

// A new password slot holding masterKey (scrypt N 2^15, r 8, p 1, as Aegis).
std::optional<QJsonObject> passwordSlot(const crypto::SecureBytes &masterKey, const QString &password);
std::optional<QJsonObject> rawSlot(const crypto::SecureBytes &masterKey, const crypto::SecureBytes &wrappingKey,
                                   SlotType type = Raw);

// The whole file, sealed again with a fresh nonce.
std::optional<QByteArray> serialise(const Content &content, const crypto::SecureBytes &masterKey,
                                    const QJsonArray &keySlots);

}
