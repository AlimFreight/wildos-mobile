// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The few primitives the vault and the importers need, on the phone's
// OpenSSL (libcrypto 3, which the platform already carries for Qt's TLS).
// Keys live in SecureBytes so they are wiped when they go out of scope.

#include <QByteArray>
#include <QByteArrayView>

#include <optional>

namespace crypto
{

// A QByteArray that is overwritten with zeros before it is freed.
class SecureBytes
{
public:
    SecureBytes() = default;
    explicit SecureBytes(qsizetype size) : m_data(size, '\0') {}
    explicit SecureBytes(QByteArray data) : m_data(std::move(data)) {}
    SecureBytes(const SecureBytes &other) : m_data(other.m_data) { m_data.detach(); }
    SecureBytes &operator=(const SecureBytes &other);
    SecureBytes(SecureBytes &&other) noexcept : m_data(std::move(other.m_data)) {}
    SecureBytes &operator=(SecureBytes &&other) noexcept;
    ~SecureBytes() { wipe(); }

    void wipe();
    bool isEmpty() const { return m_data.isEmpty(); }
    qsizetype size() const { return m_data.size(); }
    char *data() { return m_data.data(); }
    const char *constData() const { return m_data.constData(); }
    QByteArrayView view() const { return QByteArrayView(m_data); }
    // For handing to APIs that take a QByteArray; the caller must not keep it.
    const QByteArray &bytes() const { return m_data; }

private:
    QByteArray m_data;
};

QByteArray randomBytes(int size);

std::optional<SecureBytes> scrypt(QByteArrayView password, QByteArrayView salt, quint64 n, quint32 r, quint32 p,
                                  int keyLength = 32);

enum class Hash { Sha1, Sha256 };
std::optional<SecureBytes> pbkdf2(Hash hash, QByteArrayView password, QByteArrayView salt, int iterations,
                                  int keyLength = 32);

SecureBytes sha256(QByteArrayView data);

struct Sealed
{
    QByteArray ciphertext;
    QByteArray nonce; // 12 bytes
    QByteArray tag;   // 16 bytes
};

// AES-256-GCM with a fresh random 96-bit nonce.
std::optional<Sealed> seal(const SecureBytes &key, QByteArrayView plaintext);
// Fails (nullopt) when the key is wrong or anything was changed.
std::optional<SecureBytes> open(const SecureBytes &key, QByteArrayView ciphertext, QByteArrayView nonce,
                                QByteArrayView tag);

}
