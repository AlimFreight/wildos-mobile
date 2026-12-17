// SPDX-License-Identifier: GPL-3.0-or-later
#include "vault.h"

#include <QJsonDocument>
#include <QUuid>

namespace vault
{

namespace
{

QJsonObject sealedParams(const crypto::Sealed &s)
{
    return {{"nonce", QString::fromLatin1(s.nonce.toHex())}, {"tag", QString::fromLatin1(s.tag.toHex())}};
}

std::optional<crypto::SecureBytes> unwrap(const QJsonObject &slot, const crypto::SecureBytes &wrappingKey)
{
    const QJsonObject p = slot.value("key_params").toObject();
    const QByteArray key = QByteArray::fromHex(slot.value("key").toString().toLatin1());
    const QByteArray nonce = QByteArray::fromHex(p.value("nonce").toString().toLatin1());
    const QByteArray tag = QByteArray::fromHex(p.value("tag").toString().toLatin1());
    auto master = crypto::open(wrappingKey, key, nonce, tag);
    if (!master || master->size() != 32) {
        return std::nullopt;
    }
    return master;
}

}

QJsonObject Content::toJson() const
{
    QJsonObject o = extra;
    QJsonArray list;
    for (const otp::Entry &e : entries) {
        list.append(e.json);
    }
    o["version"] = o.value("version").toInt(3);
    o["entries"] = list;
    o["groups"] = groups;
    return o;
}

std::optional<Content> Content::fromJson(const QJsonObject &db, QString *error)
{
    const int version = db.value("version").toInt(-1);
    // Content versions 1 to 3 differ only in fields this app keeps as they are.
    if (version < 1 || version > 3) {
        if (error) {
            *error = QStringLiteral("This vault was made by a newer version of Aegis (content version %1).").arg(version);
        }
        return std::nullopt;
    }
    Content c;
    c.extra = db;
    c.extra.remove("entries");
    c.extra.remove("groups");
    c.groups = db.value("groups").toArray();
    for (const QJsonValue &v : db.value("entries").toArray()) {
        c.entries.append(otp::Entry{v.toObject()});
    }
    return c;
}

std::optional<File> File::parse(const QByteArray &bytes, QString *error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &pe);
    const QJsonObject root = doc.object();
    if (pe.error != QJsonParseError::NoError || !root.contains("db") || !root.contains("header")) {
        if (error) {
            *error = QStringLiteral("This is not an Aegis vault.");
        }
        return std::nullopt;
    }
    if (root.value("version").toInt() != 1) {
        if (error) {
            *error = QStringLiteral("This vault uses a format version this app does not know yet.");
        }
        return std::nullopt;
    }
    File f;
    const QJsonObject header = root.value("header").toObject();
    f.encrypted = root.value("db").isString();
    if (f.encrypted) {
        f.keySlots = header.value("slots").toArray();
        f.params = header.value("params").toObject();
        f.sealedDb = QByteArray::fromBase64(root.value("db").toString().toLatin1());
    } else {
        f.plainDb = root.value("db").toObject();
    }
    return f;
}

bool File::hasPasswordSlot() const
{
    for (const QJsonValue &s : keySlots) {
        if (s.toObject().value("type").toInt() == Password) {
            return true;
        }
    }
    return false;
}

std::optional<crypto::SecureBytes> unwrapWithPassword(const File &file, const QString &password)
{
    const QByteArray utf8 = password.toUtf8();
    for (const QJsonValue &v : file.keySlots) {
        const QJsonObject slot = v.toObject();
        if (slot.value("type").toInt() != Password) {
            continue;
        }
        const QByteArray salt = QByteArray::fromHex(slot.value("salt").toString().toLatin1());
        auto key = crypto::scrypt(utf8, salt, quint64(slot.value("n").toDouble()), quint32(slot.value("r").toInt()),
                                  quint32(slot.value("p").toInt()));
        if (!key) {
            continue;
        }
        if (auto master = unwrap(slot, *key)) {
            return master;
        }
    }
    return std::nullopt;
}

std::optional<crypto::SecureBytes> unwrapWithKey(const File &file, const QString &slotUuid,
                                                 const crypto::SecureBytes &wrappingKey)
{
    for (const QJsonValue &v : file.keySlots) {
        const QJsonObject slot = v.toObject();
        if (slot.value("uuid").toString() == slotUuid && slot.value("type").toInt() != Password) {
            return unwrap(slot, wrappingKey);
        }
    }
    return std::nullopt;
}

std::optional<Content> open(const File &file, const crypto::SecureBytes &masterKey, QString *error)
{
    if (!file.encrypted) {
        return Content::fromJson(file.plainDb, error);
    }
    const QByteArray nonce = QByteArray::fromHex(file.params.value("nonce").toString().toLatin1());
    const QByteArray tag = QByteArray::fromHex(file.params.value("tag").toString().toLatin1());
    const auto plain = crypto::open(masterKey, file.sealedDb, nonce, tag);
    if (!plain) {
        if (error) {
            *error = QStringLiteral("The vault is damaged: its contents do not match its key.");
        }
        return std::nullopt;
    }
    const QJsonObject db = QJsonDocument::fromJson(plain->bytes()).object();
    return Content::fromJson(db, error);
}

std::optional<QJsonObject> passwordSlot(const crypto::SecureBytes &masterKey, const QString &password)
{
    const QByteArray salt = crypto::randomBytes(32);
    const auto key = crypto::scrypt(password.toUtf8(), salt, 32768, 8, 1);
    if (!key) {
        return std::nullopt;
    }
    auto slot = rawSlot(masterKey, *key, Password);
    if (!slot) {
        return std::nullopt;
    }
    (*slot)["n"] = 32768;
    (*slot)["r"] = 8;
    (*slot)["p"] = 1;
    (*slot)["salt"] = QString::fromLatin1(salt.toHex());
    // Aegis marks keySlots made after its password encoding fix; ours never had the bug.
    (*slot)["repaired"] = true;
    return slot;
}

std::optional<QJsonObject> rawSlot(const crypto::SecureBytes &masterKey, const crypto::SecureBytes &wrappingKey,
                                   SlotType type)
{
    const auto sealed = crypto::seal(wrappingKey, masterKey.view());
    if (!sealed) {
        return std::nullopt;
    }
    return QJsonObject{{"type", int(type)},
                       {"uuid", QUuid::createUuid().toString(QUuid::WithoutBraces)},
                       {"key", QString::fromLatin1(sealed->ciphertext.toHex())},
                       {"key_params", sealedParams(*sealed)}};
}

std::optional<QByteArray> serialise(const Content &content, const crypto::SecureBytes &masterKey,
                                    const QJsonArray &keySlots)
{
    crypto::SecureBytes plain(QJsonDocument(content.toJson()).toJson(QJsonDocument::Compact));
    const auto sealed = crypto::seal(masterKey, plain.view());
    if (!sealed) {
        return std::nullopt;
    }
    const QJsonObject root{{"version", 1},
                           {"header", QJsonObject{{"slots", keySlots}, {"params", sealedParams(*sealed)}}},
                           {"db", QString::fromLatin1(sealed->ciphertext.toBase64())}};
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

}
