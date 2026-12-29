#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ed25519_compact.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BC_CHACHA_KEY_SIZE            32
#define BC_CHACHA_NONCE_SIZE          12
#define BC_POLY1305_TAG_SIZE          16
#define BC_NOISE_EXTRACTED_NONCE_SIZE 4
#define BC_NOISE_REPLAY_WINDOW        1024U
#define BC_NOISE_REPLAY_WORDS         32U

/* RFC 8439 ChaCha20-Poly1305 AEAD */
void bc_chacha20_poly1305_encrypt(
    const uint8_t key[BC_CHACHA_KEY_SIZE],
    const uint8_t nonce[BC_CHACHA_NONCE_SIZE],
    const uint8_t* aad,
    size_t aad_len,
    const uint8_t* pt,
    size_t pt_len,
    uint8_t* ct_out,
    uint8_t tag_out[BC_POLY1305_TAG_SIZE]);

bool bc_chacha20_poly1305_decrypt(
    const uint8_t key[BC_CHACHA_KEY_SIZE],
    const uint8_t nonce[BC_CHACHA_NONCE_SIZE],
    const uint8_t* aad,
    size_t aad_len,
    const uint8_t* ct,
    size_t ct_len,
    const uint8_t tag[BC_POLY1305_TAG_SIZE],
    uint8_t* pt_out);

/* Noise_XX_25519_ChaChaPoly_SHA256 cipher state (matches permissionlesstech/bitchat) */
typedef struct {
    bool has_key;
    bool use_extracted_nonce;
    uint8_t key[BC_CHACHA_KEY_SIZE];
    uint64_t nonce;
    uint64_t highest_rx_nonce;
    uint64_t replay_ring[BC_NOISE_REPLAY_WORDS];
} BcNoiseCipher;

typedef enum {
    BcNoiseRoleInitiator = 0,
    BcNoiseRoleResponder = 1,
} BcNoiseRole;

typedef struct {
    BcNoiseRole role;
    uint8_t step; /* 0: initial, 1: after msg1, 2: after msg2, 3: complete */
    uint8_t ck[SHA256_DIGEST_SIZE];
    uint8_t h[SHA256_DIGEST_SIZE];
    BcNoiseCipher cipher;
    uint8_t s_priv[X25519_KEY_SIZE];
    uint8_t s_pub[X25519_KEY_SIZE];
    uint8_t e_priv[X25519_KEY_SIZE];
    uint8_t e_pub[X25519_KEY_SIZE];
    bool has_e;
    uint8_t rs_pub[X25519_KEY_SIZE];
    bool has_rs;
    uint8_t re_pub[X25519_KEY_SIZE];
    bool has_re;
} BcNoiseHandshake;

void bc_noise_cipher_init(
    BcNoiseCipher* c,
    const uint8_t key[BC_CHACHA_KEY_SIZE],
    bool use_extracted_nonce);

void bc_noise_cipher_clear(BcNoiseCipher* c);

bool bc_noise_cipher_encrypt(
    BcNoiseCipher* c,
    const uint8_t* aad,
    size_t aad_len,
    const uint8_t* pt,
    size_t pt_len,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len);

bool bc_noise_cipher_decrypt(
    BcNoiseCipher* c,
    const uint8_t* aad,
    size_t aad_len,
    const uint8_t* in,
    size_t in_len,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len);

void bc_noise_hs_init(
    BcNoiseHandshake* hs,
    BcNoiseRole role,
    const uint8_t local_s_priv[X25519_KEY_SIZE],
    const uint8_t local_s_pub[X25519_KEY_SIZE]);

void bc_noise_hs_clear(BcNoiseHandshake* hs);

/* Writes next handshake message (step 0 for initiator, step 1 for responder, step 2 for initiator).
 * e_priv_rng must be 32 random bytes when generating an ephemeral key (steps 0 and 1); ignored on step 2. */
bool bc_noise_hs_write_msg(
    BcNoiseHandshake* hs,
    const uint8_t e_priv_rng[X25519_KEY_SIZE],
    const uint8_t* payload,
    size_t payload_len,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len);

/* Reads next handshake message (step 0 for responder, step 1 for initiator, step 2 for responder). */
bool bc_noise_hs_read_msg(
    BcNoiseHandshake* hs,
    const uint8_t* in,
    size_t in_len,
    uint8_t* payload_out,
    size_t payload_cap,
    size_t* payload_out_len);

bool bc_noise_hs_is_complete(const BcNoiseHandshake* hs);

/* Splits completed handshake into transport send/recv ciphers and clears handshake secrets. */
bool bc_noise_hs_split(
    BcNoiseHandshake* hs,
    BcNoiseCipher* send_out,
    BcNoiseCipher* recv_out,
    bool use_extracted_nonce);

#ifdef __cplusplus
}
#endif
