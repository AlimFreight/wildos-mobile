// SPDX-License-Identifier: GPL-3.0-or-later
#include "crypto.h"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/rand.h>

#include <memory>

namespace crypto
{

SecureBytes &SecureBytes::operator=(const SecureBytes &other)
{
    if (this != &other) {
        wipe();
        m_data = other.m_data;
        m_data.detach();
    }
    return *this;
}

SecureBytes &SecureBytes::operator=(SecureBytes &&other) noexcept
{
    if (this != &other) {
        wipe();
        m_data = std::move(other.m_data);
    }
    return *this;
}

void SecureBytes::wipe()
{
    // detach() first so a buffer shared with another QByteArray is never
    // wiped under its other owner's feet.
    if (!m_data.isEmpty()) {
        m_data.detach();
        OPENSSL_cleanse(m_data.data(), size_t(m_data.size()));
    }
    m_data.clear();
}

QByteArray randomBytes(int size)
{
    QByteArray out(size, '\0');
    if (RAND_bytes(reinterpret_cast<unsigned char *>(out.data()), size) != 1) {
        qFatal("authenticator: the system random number generator failed");
    }
    return out;
}

std::optional<SecureBytes> scrypt(QByteArrayView password, QByteArrayView salt, quint64 n, quint32 r, quint32 p,
                                  int keyLength)
{
    // Aegis uses N 2^15, r 8, p 1 (32 MB). Refuse files asking for far more,
    // which would only be a way to stall or exhaust the phone.
    if (n < 2 || (n & (n - 1)) != 0 || n > (1u << 20) || r == 0 || r > 32 || p == 0 || p > 16) {
        return std::nullopt;
    }
    SecureBytes out(keyLength);
    const quint64 maxmem = 128ull * n * r * p + (1u << 20);
    if (EVP_PBE_scrypt(password.data(), size_t(password.size()), reinterpret_cast<const unsigned char *>(salt.data()),
                       size_t(salt.size()), n, r, p, maxmem, reinterpret_cast<unsigned char *>(out.data()),
                       size_t(keyLength)) != 1) {
        return std::nullopt;
    }
    return out;
}

std::optional<SecureBytes> pbkdf2(Hash hash, QByteArrayView password, QByteArrayView salt, int iterations,
                                  int keyLength)
{
    if (iterations < 1 || iterations > 10'000'000) {
        return std::nullopt;
    }
    SecureBytes out(keyLength);
    if (PKCS5_PBKDF2_HMAC(password.data(), int(password.size()), reinterpret_cast<const unsigned char *>(salt.data()),
                          int(salt.size()), iterations, hash == Hash::Sha1 ? EVP_sha1() : EVP_sha256(), keyLength,
                          reinterpret_cast<unsigned char *>(out.data())) != 1) {
        return std::nullopt;
    }
    return out;
}

SecureBytes sha256(QByteArrayView data)
{
    SecureBytes out(32);
    unsigned int len = 32;
    EVP_Digest(data.data(), size_t(data.size()), reinterpret_cast<unsigned char *>(out.data()), &len, EVP_sha256(),
               nullptr);
    return out;
}

namespace
{
using Ctx = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;
}

std::optional<Sealed> seal(const SecureBytes &key, QByteArrayView plaintext)
{
    if (key.size() != 32) {
        return std::nullopt;
    }
    Ctx ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    Sealed s;
    s.nonce = randomBytes(12);
    s.tag.resize(16);
    s.ciphertext.resize(plaintext.size());
    int len = 0;
    if (!ctx || EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) != 1
        || EVP_EncryptInit_ex(ctx.get(), nullptr, nullptr, reinterpret_cast<const unsigned char *>(key.constData()),
                              reinterpret_cast<const unsigned char *>(s.nonce.constData())) != 1
        || EVP_EncryptUpdate(ctx.get(), reinterpret_cast<unsigned char *>(s.ciphertext.data()), &len,
                             reinterpret_cast<const unsigned char *>(plaintext.data()), int(plaintext.size())) != 1
        || EVP_EncryptFinal_ex(ctx.get(), reinterpret_cast<unsigned char *>(s.ciphertext.data()) + len, &len) != 1
        || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, 16, s.tag.data()) != 1) {
        return std::nullopt;
    }
    return s;
}

std::optional<SecureBytes> open(const SecureBytes &key, QByteArrayView ciphertext, QByteArrayView nonce,
                                QByteArrayView tag)
{
    if (key.size() != 32 || nonce.isEmpty() || tag.size() != 16) {
        return std::nullopt;
    }
    Ctx ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    SecureBytes out(ciphertext.size());
    int len = 0;
    int total = 0;
    if (!ctx || EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, int(nonce.size()), nullptr) != 1
        || EVP_DecryptInit_ex(ctx.get(), nullptr, nullptr, reinterpret_cast<const unsigned char *>(key.constData()),
                              reinterpret_cast<const unsigned char *>(nonce.data())) != 1
        || EVP_DecryptUpdate(ctx.get(), reinterpret_cast<unsigned char *>(out.data()), &len,
                             reinterpret_cast<const unsigned char *>(ciphertext.data()), int(ciphertext.size())) != 1) {
        return std::nullopt;
    }
    total = len;
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, 16, const_cast<char *>(tag.data())) != 1
        || EVP_DecryptFinal_ex(ctx.get(), reinterpret_cast<unsigned char *>(out.data()) + total, &len) != 1) {
        return std::nullopt;
    }
    return out;
}

}
