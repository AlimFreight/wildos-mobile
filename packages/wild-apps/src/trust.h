#pragma once

#include "common.h"

#include <QDateTime>
#include <QJsonObject>
#include <QMap>
#include <QSet>

// The repository key hierarchy (docs/store-hosting.md). The phone pins a
// repository's offline root keys; the root certifies an online signing
// key; the index carries that certificate and is signed by that key.
// The root alone can revoke a signing key, and the phone remembers the
// highest certificate serial it has accepted, so once a phone has seen a
// rotated key it never goes back to the one before.
namespace Trust {

// A signed document: one line of compact JSON (the payload), then one
// line {"signatures": [{"keyId": ..., "sig": base64}]} over exactly the
// payload's bytes.
struct Signed
{
    QByteArray payload;
    QMap<QString, QByteArray> signatures; // key id -> raw 64 bytes
    bool valid = false;
};
Signed parse(const QByteArray &data);

// SHA-256 of the key's DER SubjectPublicKeyInfo, in hex. Empty if the PEM
// is not an Ed25519 public key.
QString keyId(const QByteArray &publicKeyPem);

struct Cert
{
    QString keyId;
    QByteArray publicKeyPem;
    int serial = 0;
    QDateTime notAfter;
    QStringList channels;
    QString repository;
};

struct Revocations
{
    QSet<QString> keys;
    int minimumSerial = 0;
    int serial = 0;
};

// What this phone remembers about a repository, so that nobody can take
// it back to an older index or an older signing key.
struct State
{
    qint64 sequence = 0;
    int certSerial = 0;
    int revocationsSerial = 0;
};
State loadState(const Repo &repo);
void saveState(const Repo &repo, const State &state);

// Revocation lists for a repository, each checked against its roots: the
// one shipped with the system (repos.d Revocations=) and the last one
// fetched. Revocations only ever add up, so both count.
Revocations revocations(const Repo &repo);
// Checks a fetched revocation list; on success *out holds its contents.
bool checkRevocations(const Repo &repo, const QByteArray &data, Revocations *out, QString *error);

// Checks a signer object ({"certificate": base64, "signature": base64})
// against the repository's roots and revocations. channel may be empty
// (a sideloaded bundle names none).
bool checkCert(const QJsonObject &signer, const Repo &repo, const Revocations &revoked, const QString &channel,
               Cert *out, QString *error);

// Checks an index file completely, apart from freshness against State.
// Returns the index body, or an empty object with *error set.
QJsonObject checkIndex(const QByteArray &data, const Repo &repo, const Revocations &revoked, Cert *cert,
                       QString *error);

// Checks a bundle's signature file against the bundle's hash. With
// requiredKeyId set, it must come from that signing key (the key of the
// index that lists the bundle).
bool checkBundle(const QByteArray &sigFile, const QByteArray &bundleSha256, const Repo &repo,
                 const Revocations &revoked, const QString &requiredKeyId, QJsonObject *statement,
                 QString *error);

// Gzip decompression for shards. Empty on failure.
QByteArray gunzip(const QByteArray &data);
}
