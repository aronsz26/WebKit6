#ifndef WEBSIX_AUTH_CRYPTO_H
#define WEBSIX_AUTH_CRYPTO_H

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <string.h>

enum {
    WEBSIX_AUTH_KEY = 32,
    WEBSIX_AUTH_NONCE = 12,
    WEBSIX_AUTH_TAG = 16,
    WEBSIX_AUTH_OVERHEAD = WEBSIX_AUTH_KEY + WEBSIX_AUTH_NONCE + WEBSIX_AUTH_TAG,
    WEBSIX_AUTH_MAX_PAYLOAD = 20000,
    WEBSIX_AUTH_MAX_WIRE = 32768,
};

static inline int websix_auth_keypair(unsigned char secret[32], unsigned char public_key[32])
{
    if (RAND_bytes(secret, WEBSIX_AUTH_KEY) != 1)
        return 0;
    EVP_PKEY *key = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, NULL, secret, WEBSIX_AUTH_KEY);
    size_t length = WEBSIX_AUTH_KEY;
    int success = key && EVP_PKEY_get_raw_public_key(key, public_key, &length) == 1 && length == WEBSIX_AUTH_KEY;
    EVP_PKEY_free(key);
    if (!success)
        OPENSSL_cleanse(secret, WEBSIX_AUTH_KEY);
    return success;
}

static inline int websix_auth_aead_key(const unsigned char secret[32], const unsigned char peer[32],
                                       const unsigned char sender[32], const unsigned char recipient[32],
                                       unsigned char key[32])
{
    static const unsigned char salt[] = "websix-auth-v2";
    unsigned char shared[32], prk[32], info[65];
    memcpy(info, sender, 32);
    memcpy(info + 32, recipient, 32);
    info[64] = 1;

    EVP_PKEY *local = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, NULL, secret, sizeof shared);
    EVP_PKEY *other = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, NULL, peer, sizeof shared);
    EVP_PKEY_CTX *ctx = local ? EVP_PKEY_CTX_new(local, NULL) : NULL;
    size_t length = sizeof shared;
    int success = ctx && other && EVP_PKEY_derive_init(ctx) == 1 &&
        EVP_PKEY_derive_set_peer(ctx, other) == 1 &&
        EVP_PKEY_derive(ctx, shared, &length) == 1 && length == sizeof shared &&
        HMAC(EVP_sha256(), salt, sizeof salt - 1, shared, length, prk, NULL) &&
        HMAC(EVP_sha256(), prk, sizeof prk, info, sizeof info, key, NULL);

    EVP_PKEY_CTX_free(ctx);
    EVP_PKEY_free(other);
    EVP_PKEY_free(local);
    OPENSSL_cleanse(prk, sizeof prk);
    OPENSSL_cleanse(shared, sizeof shared);
    return success;
}

static inline int websix_auth_seal(const unsigned char recipient[32], const unsigned char *plain,
                                   size_t length, unsigned char *wire, size_t capacity)
{
    if (!length || length > WEBSIX_AUTH_MAX_PAYLOAD || capacity < length + WEBSIX_AUTH_OVERHEAD)
        return 0;
    unsigned char secret[32], sender[32], key[32], final[EVP_MAX_BLOCK_LENGTH];
    unsigned char *nonce = wire + WEBSIX_AUTH_KEY;
    unsigned char *cipher = nonce + WEBSIX_AUTH_NONCE;
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    int written = 0, tail = 0;
    int success = ctx && websix_auth_keypair(secret, sender) &&
        websix_auth_aead_key(secret, recipient, sender, recipient, key) &&
        RAND_bytes(nonce, WEBSIX_AUTH_NONCE) == 1 &&
        EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), NULL, key, nonce) == 1 &&
        EVP_EncryptUpdate(ctx, cipher, &written, plain, (int)length) == 1 &&
        written == (int)length && EVP_EncryptFinal_ex(ctx, final, &tail) == 1 && tail == 0 &&
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, WEBSIX_AUTH_TAG, cipher + length) == 1;
    if (success)
        memcpy(wire, sender, sizeof sender);
    OPENSSL_cleanse(key, sizeof key);
    OPENSSL_cleanse(secret, sizeof secret);
    EVP_CIPHER_CTX_free(ctx);
    return success;
}

static inline int websix_auth_open(const unsigned char secret[32], const unsigned char recipient[32],
                                   const unsigned char *wire, size_t length, unsigned char *plain, size_t capacity)
{
    if (length <= WEBSIX_AUTH_OVERHEAD || length - WEBSIX_AUTH_OVERHEAD > WEBSIX_AUTH_MAX_PAYLOAD ||
        capacity < length - WEBSIX_AUTH_OVERHEAD)
        return 0;
    const unsigned char *nonce = wire + WEBSIX_AUTH_KEY;
    const unsigned char *cipher = nonce + WEBSIX_AUTH_NONCE;
    size_t count = length - WEBSIX_AUTH_OVERHEAD;
    unsigned char tag[WEBSIX_AUTH_TAG], key[32], final[EVP_MAX_BLOCK_LENGTH];
    memcpy(tag, cipher + count, sizeof tag);

    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    int written = 0, tail = 0;
    int success = ctx && websix_auth_aead_key(secret, wire, wire, recipient, key) &&
        EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), NULL, key, nonce) == 1 &&
        EVP_DecryptUpdate(ctx, plain, &written, cipher, (int)count) == 1 &&
        written == (int)count && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, sizeof tag, tag) == 1 &&
        EVP_DecryptFinal_ex(ctx, final, &tail) == 1 && tail == 0;
    if (!success)
        OPENSSL_cleanse(plain, count);
    OPENSSL_cleanse(key, sizeof key);
    EVP_CIPHER_CTX_free(ctx);
    return success;
}

static inline size_t websix_auth_wire_encode(const unsigned char *wire, size_t length, char *out, size_t capacity)
{
    size_t count = 4 * ((length + 2) / 3);
    if (!length || length > WEBSIX_AUTH_MAX_PAYLOAD + WEBSIX_AUTH_OVERHEAD || capacity <= count)
        return 0;
    if (EVP_EncodeBlock((unsigned char *)out, wire, (int)length) != (int)count)
        return 0;
    for (size_t i = 0; i < count; ++i) {
        if (out[i] == '+') out[i] = '-';
        if (out[i] == '/') out[i] = '_';
    }
    out[count] = '\0';
    return count;
}

static inline size_t websix_auth_wire_decode(const char *text, size_t length, unsigned char *out, size_t capacity)
{
    if (length == 0 || length % 4 || length > WEBSIX_AUTH_MAX_WIRE || capacity < length / 4 * 3)
        return 0;
    unsigned char base64[WEBSIX_AUTH_MAX_WIRE];
    size_t padding = 0;
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c == '=' && i >= length - 2)
            ++padding;
        else if (padding || !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                             (c >= '0' && c <= '9') || c == '-' || c == '_'))
            return 0;
        base64[i] = c == '-' ? '+' : c == '_' ? '/' : c;
    }
    int decoded = EVP_DecodeBlock(out, base64, (int)length);
    return decoded > 0 && (size_t)decoded > padding ? (size_t)decoded - padding : 0;
}

#endif
