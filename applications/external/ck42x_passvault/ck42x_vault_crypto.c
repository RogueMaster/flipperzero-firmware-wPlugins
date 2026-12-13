#include "ck42x_vault_crypto.h"

#include "ck42x_sha256.h"

#include <string.h>

const uint8_t ck_vc_magic_v1[CK_VC_MAGIC_LEN] = {'C', 'K', 'P', 'V', '1', 0, 0, 0};
const uint8_t ck_vc_magic_v2[CK_VC_MAGIC_LEN] = {'C', 'K', 'P', 'V', '2', 0, 0, 0};

static const char ck_vc_legacy_domain[] = "CK42X-PassVault-KDF-v1";
static const char ck_vc_kdf_domain[] = "CK42X-PassVault-KDF-v2";
static const char ck_vc_kek_domain[] = "CK42X-PassVault-KEK-v2";
static const char ck_vc_device_domain[] = "CK42X-PassVault-device-v2";

#define CK_VC_BLOCK 64U

CkVaultFormat ck_vc_detect(const uint8_t* file, size_t length) {
    if(!file) return CkVaultFormatUnknown;
    if(length >= CK_VC_V2_HDR_LEN && memcmp(file, ck_vc_magic_v2, CK_VC_MAGIC_LEN) == 0)
        return CkVaultFormatV2;
    if(length >= CK_VC_V1_HDR_LEN && memcmp(file, ck_vc_magic_v1, CK_VC_MAGIC_LEN) == 0)
        return CkVaultFormatV1;
    return CkVaultFormatUnknown;
}

bool ck_vc_parse_keyblock(const uint8_t* file, size_t length, CkVaultKeyBlock* out) {
    if(ck_vc_detect(file, length) != CkVaultFormatV2 || !out) return false;
    const uint8_t* p = file + CK_VC_MAGIC_LEN;
    uint32_t iterations = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
                          ((uint32_t)p[3] << 24);
    uint8_t flags = p[4];
    if(iterations < CK_VC_MIN_ITERATIONS || iterations > CK_VC_MAX_ITERATIONS) return false;
    uint8_t combo_len = p[5];
    if(flags & (uint8_t)~CK_VC_FLAGS_KNOWN) return false;
    if(flags & CK_VC_FLAG_COMBO) {
        if(combo_len == 0 || combo_len > CK_VC_COMBO_MAX_LEN) return false;
    } else if(combo_len) {
        return false;
    }
    if(p[6] || p[7]) return false;
    p += 8;

    out->iterations = iterations;
    out->flags = flags;
    out->combo_len = combo_len;
    memcpy(out->salt, p, CK_VC_SALT_LEN);
    p += CK_VC_SALT_LEN;
    memcpy(out->wrap_nonce, p, CK_VC_NONCE_LEN);
    p += CK_VC_NONCE_LEN;
    memcpy(out->wrap_tag, p, CK_VC_TAG_LEN);
    p += CK_VC_TAG_LEN;
    memcpy(out->wrapped_key, p, CK_VC_KEY_LEN);
    return true;
}

void ck_vc_write_keyblock(const CkVaultKeyBlock* block, uint8_t out[CK_VC_V2_KEYBLOCK_LEN]) {
    uint8_t* p = out;
    memcpy(p, ck_vc_magic_v2, CK_VC_MAGIC_LEN);
    p += CK_VC_MAGIC_LEN;
    p[0] = (uint8_t)block->iterations;
    p[1] = (uint8_t)(block->iterations >> 8);
    p[2] = (uint8_t)(block->iterations >> 16);
    p[3] = (uint8_t)(block->iterations >> 24);
    p[4] = block->flags;
    p[5] = (block->flags & CK_VC_FLAG_COMBO) ? block->combo_len : 0;
    p[6] = p[7] = 0;
    p += 8;
    memcpy(p, block->salt, CK_VC_SALT_LEN);
    p += CK_VC_SALT_LEN;
    memcpy(p, block->wrap_nonce, CK_VC_NONCE_LEN);
    p += CK_VC_NONCE_LEN;
    memcpy(p, block->wrap_tag, CK_VC_TAG_LEN);
    p += CK_VC_TAG_LEN;
    memcpy(p, block->wrapped_key, CK_VC_KEY_LEN);
}

bool ck_vc_pin_ok_for_new(const char* pin) {
    return pin && strlen(pin) >= CK_VC_PIN_MIN_LEN;
}

uint8_t ck_vc_combo_len(const CkVaultKeyBlock* block) {
    if(!block || !(block->flags & CK_VC_FLAG_COMBO)) return 0;
    return block->combo_len;
}

/* HMAC with the pad blocks absorbed once, so each PBKDF2 round costs two compressions. */
typedef struct {
    CkSha256 inner;
    CkSha256 outer;
} CkHmacKey;

static void ck_hmac_key_init(CkHmacKey* hmac, const uint8_t* key, size_t key_length) {
    uint8_t block[CK_VC_BLOCK];
    memset(block, 0, sizeof(block));
    if(key_length > CK_VC_BLOCK) {
        ck_sha256(key, key_length, block);
    } else if(key_length) {
        memcpy(block, key, key_length);
    }
    for(size_t i = 0; i < CK_VC_BLOCK; i++)
        block[i] ^= 0x36;
    ck_sha256_init(&hmac->inner);
    ck_sha256_update(&hmac->inner, block, sizeof(block));
    for(size_t i = 0; i < CK_VC_BLOCK; i++)
        block[i] ^= 0x36 ^ 0x5c;
    ck_sha256_init(&hmac->outer);
    ck_sha256_update(&hmac->outer, block, sizeof(block));
    ck_secure_zero(block, sizeof(block));
}

static void ck_hmac_finish(const CkHmacKey* hmac, CkSha256* inner, uint8_t out[32]) {
    uint8_t digest[32];
    CkSha256 outer = hmac->outer;
    ck_sha256_final(inner, digest);
    ck_sha256_update(&outer, digest, sizeof(digest));
    ck_sha256_final(&outer, out);
    ck_secure_zero(digest, sizeof(digest));
    ck_secure_zero(&outer, sizeof(outer));
}

void ck_vc_hmac_sha256(
    const uint8_t* key,
    size_t key_length,
    const uint8_t* message,
    size_t message_length,
    uint8_t out[32]) {
    CkHmacKey hmac;
    ck_hmac_key_init(&hmac, key, key_length);
    CkSha256 inner = hmac.inner;
    ck_sha256_update(&inner, message, message_length);
    ck_hmac_finish(&hmac, &inner, out);
    ck_secure_zero(&inner, sizeof(inner));
    ck_secure_zero(&hmac, sizeof(hmac));
}

void ck_vc_pbkdf2_sha256(
    const uint8_t* password,
    size_t password_length,
    const uint8_t* salt,
    size_t salt_length,
    uint32_t iterations,
    uint8_t* out,
    size_t out_length) {
    CkHmacKey hmac;
    CkSha256 inner;
    uint8_t u[32];
    uint8_t t[32];
    ck_hmac_key_init(&hmac, password, password_length);

    for(uint32_t index = 1; out_length; index++) {
        uint8_t counter[4] = {
            (uint8_t)(index >> 24), (uint8_t)(index >> 16), (uint8_t)(index >> 8), (uint8_t)index};
        inner = hmac.inner;
        ck_sha256_update(&inner, salt, salt_length);
        ck_sha256_update(&inner, counter, sizeof(counter));
        ck_hmac_finish(&hmac, &inner, u);
        memcpy(t, u, sizeof(t));
        for(uint32_t round = 1; round < iterations; round++) {
            inner = hmac.inner;
            ck_sha256_update(&inner, u, sizeof(u));
            ck_hmac_finish(&hmac, &inner, u);
            for(size_t i = 0; i < sizeof(t); i++)
                t[i] ^= u[i];
        }
        size_t take = out_length < sizeof(t) ? out_length : sizeof(t);
        memcpy(out, t, take);
        out += take;
        out_length -= take;
    }

    ck_secure_zero(u, sizeof(u));
    ck_secure_zero(t, sizeof(t));
    ck_secure_zero(&inner, sizeof(inner));
    ck_secure_zero(&hmac, sizeof(hmac));
}

void ck_vc_legacy_kdf(
    const char* pin,
    const uint8_t salt[CK_VC_SALT_LEN],
    uint8_t key[CK_VC_KEY_LEN]) {
    uint8_t block[32];
    uint8_t round_le[4];
    CkSha256 ctx;
    size_t pin_length = strlen(pin);

    ck_sha256_init(&ctx);
    ck_sha256_update(&ctx, (const uint8_t*)ck_vc_legacy_domain, sizeof(ck_vc_legacy_domain) - 1);
    ck_sha256_update(&ctx, salt, CK_VC_SALT_LEN);
    ck_sha256_update(&ctx, (const uint8_t*)pin, pin_length);
    ck_sha256_final(&ctx, block);

    for(uint32_t round = 0; round < 4096; round++) {
        round_le[0] = (uint8_t)round;
        round_le[1] = (uint8_t)(round >> 8);
        round_le[2] = (uint8_t)(round >> 16);
        round_le[3] = (uint8_t)(round >> 24);
        ck_sha256_init(&ctx);
        ck_sha256_update(
            &ctx, (const uint8_t*)ck_vc_legacy_domain, sizeof(ck_vc_legacy_domain) - 1);
        ck_sha256_update(&ctx, block, sizeof(block));
        ck_sha256_update(&ctx, salt, CK_VC_SALT_LEN);
        ck_sha256_update(&ctx, (const uint8_t*)pin, pin_length);
        ck_sha256_update(&ctx, round_le, sizeof(round_le));
        ck_sha256_final(&ctx, block);
    }

    memcpy(key, block, CK_VC_KEY_LEN);
    ck_secure_zero(block, sizeof(block));
    ck_secure_zero(&ctx, sizeof(ctx));
}

void ck_vc_device_challenge(const uint8_t salt[CK_VC_SALT_LEN], uint8_t challenge[32]) {
    CkSha256 ctx;
    ck_sha256_init(&ctx);
    ck_sha256_update(&ctx, (const uint8_t*)ck_vc_device_domain, sizeof(ck_vc_device_domain) - 1);
    ck_sha256_update(&ctx, salt, CK_VC_SALT_LEN);
    ck_sha256_final(&ctx, challenge);
}

void ck_vc_kek(
    const char* pin,
    const CkVaultKeyBlock* block,
    const uint8_t device_secret[32],
    uint8_t kek[CK_VC_KEY_LEN]) {
    uint8_t salt[sizeof(ck_vc_kdf_domain) - 1 + CK_VC_SALT_LEN];
    uint8_t stretched[CK_VC_KEY_LEN];
    uint8_t message[sizeof(ck_vc_kek_domain) - 1 + 32];
    size_t message_length = sizeof(ck_vc_kek_domain) - 1;

    memcpy(salt, ck_vc_kdf_domain, sizeof(ck_vc_kdf_domain) - 1);
    memcpy(salt + sizeof(ck_vc_kdf_domain) - 1, block->salt, CK_VC_SALT_LEN);
    ck_vc_pbkdf2_sha256(
        (const uint8_t*)pin,
        strlen(pin),
        salt,
        sizeof(salt),
        block->iterations,
        stretched,
        sizeof(stretched));

    memcpy(message, ck_vc_kek_domain, message_length);
    if(device_secret) {
        memcpy(message + message_length, device_secret, 32);
        message_length += 32;
    }
    ck_vc_hmac_sha256(stretched, sizeof(stretched), message, message_length, kek);

    ck_secure_zero(stretched, sizeof(stretched));
    ck_secure_zero(message, sizeof(message));
}
