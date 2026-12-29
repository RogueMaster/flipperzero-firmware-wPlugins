#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <storage/storage.h>

#include "../bitchat_proto.h"
#include "../crypto/ed25519_compact.h"
#include "../crypto/noise_xx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BITCHAT_CRYPTO_PLUGIN_ID   "bitchat_crypto"
#define BITCHAT_CRYPTO_PLUGIN_API  1U
#define BITCHAT_CRYPTO_PLUGIN_PATH APP_ASSETS_PATH("plugins/bitchat_crypto.fal")

#define BITCHAT_INFLATE_PLUGIN_ID   "bitchat_inflate"
#define BITCHAT_INFLATE_PLUGIN_API  1U
#define BITCHAT_INFLATE_PLUGIN_PATH APP_ASSETS_PATH("plugins/bitchat_inflate.fal")

#define BITCHAT_CONFIG_PLUGIN_ID   "bitchat_config"
#define BITCHAT_CONFIG_PLUGIN_API  1U
#define BITCHAT_CONFIG_PLUGIN_PATH APP_ASSETS_PATH("plugins/bitchat_config.fal")

typedef struct {
    size_t size;
    void (*sha256)(const uint8_t* data, size_t len, uint8_t out[SHA256_DIGEST_SIZE]);
    void (*x25519_public_key)(uint8_t pub[X25519_KEY_SIZE], const uint8_t secret[X25519_KEY_SIZE]);
    void (*ed25519_public_key)(
        uint8_t pub[ED25519_PUBKEY_SIZE],
        const uint8_t seed[ED25519_SEED_SIZE]);
    void (*ed25519_sign)(
        uint8_t sig[ED25519_SIG_SIZE],
        const uint8_t* msg,
        size_t msg_len,
        const uint8_t seed[ED25519_SEED_SIZE],
        const uint8_t pub[ED25519_PUBKEY_SIZE]);
    bool (*ed25519_verify)(
        const uint8_t sig[ED25519_SIG_SIZE],
        const uint8_t* msg,
        size_t msg_len,
        const uint8_t pub[ED25519_PUBKEY_SIZE]);
    bool (*noise_cipher_encrypt)(
        BcNoiseCipher* c,
        const uint8_t* aad,
        size_t aad_len,
        const uint8_t* pt,
        size_t pt_len,
        uint8_t* out,
        size_t out_cap,
        size_t* out_len);
    bool (*noise_cipher_decrypt)(
        BcNoiseCipher* c,
        const uint8_t* aad,
        size_t aad_len,
        const uint8_t* in,
        size_t in_len,
        uint8_t* out,
        size_t out_cap,
        size_t* out_len);
    void (*noise_hs_init)(
        BcNoiseHandshake* hs,
        BcNoiseRole role,
        const uint8_t local_s_priv[X25519_KEY_SIZE],
        const uint8_t local_s_pub[X25519_KEY_SIZE]);
    bool (*noise_hs_write_msg)(
        BcNoiseHandshake* hs,
        const uint8_t e_priv_rng[X25519_KEY_SIZE],
        const uint8_t* payload,
        size_t payload_len,
        uint8_t* out,
        size_t out_cap,
        size_t* out_len);
    bool (*noise_hs_read_msg)(
        BcNoiseHandshake* hs,
        const uint8_t* in,
        size_t in_len,
        uint8_t* payload_out,
        size_t payload_cap,
        size_t* payload_out_len);
    bool (*noise_hs_split)(
        BcNoiseHandshake* hs,
        BcNoiseCipher* send_out,
        BcNoiseCipher* recv_out,
        bool use_extracted_nonce);
} BitchatCryptoApi;

typedef struct {
    size_t size;
    bool (*inflate_exact)(const uint8_t* src, size_t src_len, uint8_t* out, size_t expected_len);
} BitchatInflateApi;

typedef struct {
    size_t size;
    void (*presets_init_defaults)(BitchatPresets* p);
    bool (*presets_parse_buffer)(BitchatPresets* p, const char* text, size_t text_len);
    void (*config_parse)(const char* text, BitchatConfig* out);
    size_t (*config_format)(
        const BitchatIdentity* id,
        int64_t clock_offset_ms,
        BitchatAlertMode alert_mode,
        char* out,
        size_t out_cap);
} BitchatConfigApi;

typedef struct {
    void* storage;
    void* module;
    const void* api;
} BitchatFalHandle;

bool bitchat_fal_open(
    BitchatFalHandle* handle,
    const char* path,
    const char* expected_appid,
    uint32_t expected_api_version,
    size_t min_api_size);

void bitchat_fal_close(BitchatFalHandle* handle);

#ifdef __cplusplus
}
#endif
