#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ED25519_SEED_SIZE   32
#define ED25519_PUBKEY_SIZE 32
#define ED25519_SIG_SIZE    64
#define X25519_KEY_SIZE     32
#define SHA256_DIGEST_SIZE  32
#define SHA512_DIGEST_SIZE  64

/* SHA-256 */
typedef struct {
    uint32_t state[8];
    uint64_t total_len;
    uint8_t buf[64];
    size_t buf_len;
} BcSha256Ctx;

void bc_sha256_init(BcSha256Ctx* ctx);
void bc_sha256_update(BcSha256Ctx* ctx, const uint8_t* data, size_t len);
void bc_sha256_final(BcSha256Ctx* ctx, uint8_t out[SHA256_DIGEST_SIZE]);
void bc_sha256(const uint8_t* data, size_t len, uint8_t out[SHA256_DIGEST_SIZE]);

/* HMAC-SHA256 */
void bc_hmac_sha256(
    const uint8_t* key,
    size_t key_len,
    const uint8_t* data,
    size_t data_len,
    uint8_t out[SHA256_DIGEST_SIZE]);

/* SHA-512 */
typedef struct {
    uint64_t state[8];
    uint64_t count[2];
    uint8_t buf[128];
} BcSha512Ctx;

void bc_sha512_init(BcSha512Ctx* ctx);
void bc_sha512_update(BcSha512Ctx* ctx, const uint8_t* data, size_t len);
void bc_sha512_final(BcSha512Ctx* ctx, uint8_t out[SHA512_DIGEST_SIZE]);
void bc_sha512(const uint8_t* data, size_t len, uint8_t out[SHA512_DIGEST_SIZE]);

/* X25519 (Curve25519 Diffie-Hellman) */
void bc_x25519_public_key(
    uint8_t pub[X25519_KEY_SIZE],
    const uint8_t secret[X25519_KEY_SIZE]);

/* Returns false if the resulting shared secret is all-zero (low-order peer key). */
bool bc_x25519_shared_secret(
    uint8_t out[X25519_KEY_SIZE],
    const uint8_t secret[X25519_KEY_SIZE],
    const uint8_t peer_pub[X25519_KEY_SIZE]);

/* Ed25519 (RFC 8032) */
void bc_ed25519_public_key(
    uint8_t pub[ED25519_PUBKEY_SIZE],
    const uint8_t seed[ED25519_SEED_SIZE]);

void bc_ed25519_sign(
    uint8_t sig[ED25519_SIG_SIZE],
    const uint8_t* msg,
    size_t msg_len,
    const uint8_t seed[ED25519_SEED_SIZE],
    const uint8_t pub[ED25519_PUBKEY_SIZE]);

bool bc_ed25519_verify(
    const uint8_t sig[ED25519_SIG_SIZE],
    const uint8_t* msg,
    size_t msg_len,
    const uint8_t pub[ED25519_PUBKEY_SIZE]);

#ifdef __cplusplus
}
#endif
