#include "trust.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimeZone>

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

#include <zlib.h>

namespace {

const QString kCertType = QStringLiteral("org.wildos.apps.signing-key");
const QString kIndexType = QStringLiteral("org.wildos.apps.index");
const QString kRevocationsType = QStringLiteral("org.wildos.apps.revocations");
const QString kBundleType = QStringLiteral("org.wildos.apps.bundle");

QDateTime parseTime(const QJsonValue &v)
{
    QDateTime t = QDateTime::fromString(v.toString(), Qt::ISODate);
    t.setTimeZone(QTimeZone::UTC);
    return t;
}

QJsonObject object(const QByteArray &json)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    return pe.error == QJsonParseError::NoError && doc.isObject() ? doc.object() : QJsonObject();
}

QString statePath(const Repo &repo)
{
    return Paths::repoCache(repo.name) + "/state.json";
}

// Any of the repository's roots signed the payload.
bool signedByRoot(const Repo &repo, const Trust::Signed &doc)
{
    for (const QByteArray &root : repo.roots) {
        const QByteArray sig = doc.signatures.value(Trust::keyId(root));
        if (!sig.isEmpty() && Crypto::verify(root, doc.payload, sig)) {
            return true;
        }
    }
    return false;
}

void merge(Trust::Revocations *into, const Trust::Revocations &from)
{
    into->keys.unite(from.keys);
    into->minimumSerial = qMax(into->minimumSerial, from.minimumSerial);
    into->serial = qMax(into->serial, from.serial);
}

} // namespace

Trust::Signed Trust::parse(const QByteArray &data)
{
    Signed out;
    const qsizetype nl = data.indexOf('\n');
    if (nl <= 0) {
        return out;
    }
    out.payload = data.left(nl);
    const QJsonObject sigs = object(data.mid(nl + 1).trimmed());
    for (const QJsonValue &v : sigs.value("signatures").toArray()) {
        const QJsonObject s = v.toObject();
        out.signatures.insert(s.value("keyId").toString(),
                              QByteArray::fromBase64(s.value("sig").toString().toLatin1()));
    }
    out.valid = !out.signatures.isEmpty();
    return out;
}

QString Trust::keyId(const QByteArray &publicKeyPem)
{
    BIO *bio = BIO_new_mem_buf(publicKeyPem.constData(), int(publicKeyPem.size()));
    EVP_PKEY *key = PEM_read_bio_PUBKEY(bio, nullptr, nullptr, nullptr);
    BIO_free(bio);
    if (!key || EVP_PKEY_get_base_id(key) != EVP_PKEY_ED25519) {
        EVP_PKEY_free(key);
        return {};
    }
    unsigned char *der = nullptr;
    const int len = i2d_PUBKEY(key, &der);
    EVP_PKEY_free(key);
    if (len <= 0) {
        return {};
    }
    const QByteArray hex = Crypto::sha256Hex(QByteArray(reinterpret_cast<const char *>(der), len));
    OPENSSL_free(der);
    return QString::fromLatin1(hex);
}

// One file per repository: the key serials hold for every channel, the
// sequence is per channel, since each channel counts its own indexes.
Trust::State Trust::loadState(const Repo &repo)
{
    const QJsonObject o = readJsonFile(statePath(repo));
    State s;
    s.sequence = qint64(o.value("sequences").toObject().value(repo.channel).toDouble());
    s.certSerial = o.value("certSerial").toInt();
    s.revocationsSerial = o.value("revocationsSerial").toInt();
    return s;
}

void Trust::saveState(const Repo &repo, const State &s)
{
    QJsonObject o = readJsonFile(statePath(repo));
    QJsonObject sequences = o.value("sequences").toObject();
    sequences.insert(repo.channel, double(s.sequence));
    o.insert("sequences", sequences);
    o.insert("certSerial", qMax(s.certSerial, o.value("certSerial").toInt()));
    o.insert("revocationsSerial", qMax(s.revocationsSerial, o.value("revocationsSerial").toInt()));
    writeJsonFile(statePath(repo), o);
}

bool Trust::checkRevocations(const Repo &repo, const QByteArray &data, Revocations *out, QString *error)
{
    const Signed doc = parse(data);
    if (!doc.valid || !signedByRoot(repo, doc)) {
        *error = QStringLiteral("the revocation list is not signed by the repository's root key");
        return false;
    }
    const QJsonObject body = object(doc.payload);
    if (body.value("type").toString() != kRevocationsType || body.value("format").toInt() != 1) {
        *error = QStringLiteral("not a format 1 revocation list");
        return false;
    }
    Revocations r;
    for (const QJsonValue &v : body.value("revoked").toArray()) {
        r.keys.insert(v.toObject().value("keyId").toString());
    }
    r.minimumSerial = body.value("minimumSerial").toInt();
    r.serial = body.value("serial").toInt();
    *out = r;
    return true;
}

Trust::Revocations Trust::revocations(const Repo &repo)
{
    Revocations all;
    for (const QString &path : {repo.revocationsFile, Paths::repoCache(repo.name) + "/revocations.json"}) {
        QFile f(path);
        if (path.isEmpty() || !f.open(QIODevice::ReadOnly)) {
            continue;
        }
        Revocations one;
        QString error;
        if (checkRevocations(repo, f.readAll(), &one, &error)) {
            merge(&all, one);
        } else {
            qWarning("wild-apps: %s: %s", qPrintable(path), qPrintable(error));
        }
    }
    return all;
}

bool Trust::checkCert(const QJsonObject &signer, const Repo &repo, const Revocations &revoked, const QString &channel,
                      Cert *out, QString *error)
{
    const QByteArray payload = QByteArray::fromBase64(signer.value("certificate").toString().toLatin1());
    const QByteArray sig = QByteArray::fromBase64(signer.value("signature").toString().toLatin1());
    const QJsonObject body = object(payload);
    bool rooted = false;
    for (const QByteArray &root : repo.roots) {
        if (keyId(root) == body.value("rootKeyId").toString() && Crypto::verify(root, payload, sig)) {
            rooted = true;
        }
    }
    if (!rooted || body.value("type").toString() != kCertType) {
        *error = QStringLiteral("the signing key is not certified by the repository's root key");
        return false;
    }
    Cert c;
    c.publicKeyPem = body.value("publicKey").toString().toLatin1();
    c.keyId = keyId(c.publicKeyPem);
    c.serial = body.value("serial").toInt();
    c.notAfter = parseTime(body.value("notAfter"));
    c.repository = body.value("repository").toString();
    for (const QJsonValue &v : body.value("channels").toArray()) {
        c.channels.append(v.toString());
    }
    if (c.keyId.isEmpty() || c.keyId != body.value("keyId").toString()) {
        *error = QStringLiteral("the signing certificate names the wrong key");
        return false;
    }
    if (revoked.keys.contains(c.keyId)) {
        *error = QStringLiteral("the signing key %1 has been revoked").arg(c.keyId.left(16));
        return false;
    }
    if (c.serial < revoked.minimumSerial) {
        *error = QStringLiteral("the signing key %1 has been retired").arg(c.keyId.left(16));
        return false;
    }
    if (!c.notAfter.isValid() || c.notAfter < QDateTime::currentDateTimeUtc()) {
        *error = QStringLiteral("the signing key's certificate has expired");
        return false;
    }
    if (!channel.isEmpty() && !c.channels.contains(channel)) {
        *error = QStringLiteral("the signing key is not allowed to sign the %1 channel").arg(channel);
        return false;
    }
    *out = c;
    return true;
}

QJsonObject Trust::checkIndex(const QByteArray &data, const Repo &repo, const Revocations &revoked, Cert *cert,
                              QString *error)
{
    const Signed doc = parse(data);
    const QJsonObject body = object(doc.payload);
    if (!doc.valid || body.value("format").toInt() != 2 || body.value("type").toString() != kIndexType) {
        *error = QStringLiteral("not a format 2 index");
        return {};
    }
    if (!checkCert(body.value("signer").toObject(), repo, revoked, repo.channel, cert, error)) {
        return {};
    }
    const QByteArray sig = doc.signatures.value(cert->keyId);
    if (sig.isEmpty() || !Crypto::verify(cert->publicKeyPem, doc.payload, sig)) {
        *error = QStringLiteral("the index is not signed by its signing key");
        return {};
    }
    if (body.value("channel").toString() != repo.channel) {
        *error = QStringLiteral("the index is for the %1 channel, not %2")
                     .arg(body.value("channel").toString(), repo.channel);
        return {};
    }
    // A signed index that stops being renewed goes stale, so a mirror
    // cannot keep serving an old one for ever to hold back fixes.
    if (parseTime(body.value("expires")) < QDateTime::currentDateTimeUtc()) {
        *error = QStringLiteral("the index expired on %1; the repository has not been renewed")
                     .arg(body.value("expires").toString());
        return {};
    }
    return body;
}

bool Trust::checkBundle(const QByteArray &sigFile, const QByteArray &bundleSha256, const Repo &repo,
                        const Revocations &revoked, const QString &requiredKeyId, QJsonObject *statement,
                        QString *error)
{
    const Signed doc = parse(sigFile);
    const QJsonObject body = object(doc.payload);
    if (!doc.valid || body.value("type").toString() != kBundleType) {
        *error = QStringLiteral("the bundle's signature file is not readable");
        return false;
    }
    Cert cert;
    if (!checkCert(body.value("signer").toObject(), repo, revoked, QString(), &cert, error)) {
        return false;
    }
    if (!requiredKeyId.isEmpty() && cert.keyId != requiredKeyId) {
        *error = QStringLiteral("the bundle is signed by %1, not by the key that signs the index")
                     .arg(cert.keyId.left(16));
        return false;
    }
    const QByteArray sig = doc.signatures.value(cert.keyId);
    if (sig.isEmpty() || !Crypto::verify(cert.publicKeyPem, doc.payload, sig)) {
        *error = QStringLiteral("the bundle's signature is wrong");
        return false;
    }
    if (body.value("sha256").toString().toLatin1() != bundleSha256) {
        *error = QStringLiteral("the signature is for a different bundle");
        return false;
    }
    *statement = body;
    return true;
}

QByteArray Trust::gunzip(const QByteArray &data)
{
    z_stream zs = {};
    // 16 + MAX_WBITS: a gzip header, not a raw zlib stream.
    if (inflateInit2(&zs, 16 + MAX_WBITS) != Z_OK) {
        return {};
    }
    zs.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    zs.avail_in = uInt(data.size());
    QByteArray out;
    char buf[65536];
    int rc = Z_OK;
    // Shards are a few hundred kilobytes; anything far larger is not one.
    constexpr qsizetype kMax = 64 * 1024 * 1024;
    while (rc == Z_OK) {
        zs.next_out = reinterpret_cast<Bytef *>(buf);
        zs.avail_out = sizeof(buf);
        rc = inflate(&zs, Z_NO_FLUSH);
        out.append(buf, qsizetype(sizeof(buf) - zs.avail_out));
        if (out.size() > kMax) {
            rc = Z_DATA_ERROR;
        }
    }
    inflateEnd(&zs);
    return rc == Z_STREAM_END ? out : QByteArray();
}
