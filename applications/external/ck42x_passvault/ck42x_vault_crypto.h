#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Vault key handling, free of Furi so it runs in host tests.
 *
 * v1 (CKPV1): data key = 4096 rounds of salted SHA-256 over the PIN.
 * v2 (CKPV2): a random data key is wrapped (AES-GCM, done by the caller) under
 * a key-encryption key built from PBKDF2-HMAC-SHA256(PIN) mixed with a
 * per-device secret from the Flipper's secure enclave. Upgrading a v1 vault
 * keeps its data key, so the FIDO2 store encrypted under it still opens.
 */

#define CK_VC_KEY_LEN   32U
#define CK_VC_SALT_LEN  16U
#define CK_VC_NONCE_LEN 12U
#define CK_VC_TAG_LEN   16U
#define CK_VC_MAGIC_LEN 8U

#define CK_VC_PIN_MIN_LEN        6U
#define CK_VC_LEGACY_PIN_MIN_LEN 4U

#define CK_VC_FLAG_DEVICE_BOUND 0x01U
/* The secret is a combo-lock move run; the byte after flags holds its length. */
#define CK_VC_FLAG_COMBO        0x02U
#define CK_VC_FLAGS_KNOWN       (CK_VC_FLAG_DEVICE_BOUND | CK_VC_FLAG_COMBO)
#define CK_VC_COMBO_MAX_LEN     32U
#define CK_VC_MIN_ITERATIONS    1000U
#define CK_VC_MAX_ITERATIONS    2000000U

#define CK_VC_V1_HDR_LEN    (CK_VC_MAGIC_LEN + CK_VC_SALT_LEN + CK_VC_NONCE_LEN + CK_VC_TAG_LEN)
/* magic | iterations u32le | flags | combo len | 2 reserved | salt: authenticated, never secret */
#define CK_VC_V2_PREFIX_LEN (CK_VC_MAGIC_LEN + 4U + 1U + 3U + CK_VC_SALT_LEN)
#define CK_VC_V2_KEYBLOCK_LEN \
    (CK_VC_V2_PREFIX_LEN + CK_VC_NONCE_LEN + CK_VC_TAG_LEN + CK_VC_KEY_LEN)
#define CK_VC_V2_HDR_LEN (CK_VC_V2_KEYBLOCK_LEN + CK_VC_NONCE_LEN + CK_VC_TAG_LEN)

extern const uint8_t ck_vc_magic_v1[CK_VC_MAGIC_LEN];
extern const uint8_t ck_vc_magic_v2[CK_VC_MAGIC_LEN];

typedef enum {
    CkVaultFormatUnknown = 0,
    CkVaultFormatV1,
    CkVaultFormatV2,
} CkVaultFormat;

typedef struct {
    uint32_t iterations;
    uint8_t flags;
    uint8_t combo_len;
    uint8_t salt[CK_VC_SALT_LEN];
    uint8_t wrap_nonce[CK_VC_NONCE_LEN];
    uint8_t wrap_tag[CK_VC_TAG_LEN];
    uint8_t wrapped_key[CK_VC_KEY_LEN];
} CkVaultKeyBlock;

CkVaultFormat ck_vc_detect(const uint8_t* file, size_t length);
bool ck_vc_parse_keyblock(const uint8_t* file, size_t length, CkVaultKeyBlock* out);
void ck_vc_write_keyblock(const CkVaultKeyBlock* block, uint8_t out[CK_VC_V2_KEYBLOCK_LEN]);

bool ck_vc_pin_ok_for_new(const char* pin);

/* Move count of a combo-locked vault, 0 for a typed-PIN vault. */
uint8_t ck_vc_combo_len(const CkVaultKeyBlock* block);

void ck_vc_hmac_sha256(
    const uint8_t* key,
    size_t key_length,
    const uint8_t* message,
    size_t message_length,
    uint8_t out[32]);
void ck_vc_pbkdf2_sha256(
    const uint8_t* password,
    size_t password_length,
    const uint8_t* salt,
    size_t salt_length,
    uint32_t iterations,
    uint8_t* out,
    size_t out_length);

void ck_vc_legacy_kdf(
    const char* pin,
    const uint8_t salt[CK_VC_SALT_LEN],
    uint8_t key[CK_VC_KEY_LEN]);

/* Input block the enclave encrypts to produce the device secret for this salt. */
void ck_vc_device_challenge(const uint8_t salt[CK_VC_SALT_LEN], uint8_t challenge[32]);

/* device_secret may be NULL only for vaults without CK_VC_FLAG_DEVICE_BOUND. */
void ck_vc_kek(
    const char* pin,
    const CkVaultKeyBlock* block,
    const uint8_t device_secret[32],
    uint8_t kek[CK_VC_KEY_LEN]);
