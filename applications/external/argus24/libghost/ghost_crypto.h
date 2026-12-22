#ifndef GHOST_CRYPTO_H
#define GHOST_CRYPTO_H

#include "ghost_config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t enc_key[32];                /* ChaCha20 encryption key */
    uint8_t mac_key[16];                /* SipHash-2-4 authentication key */
    uint8_t rf_addr[5];                 /* 5-byte sanitized nRF24 Enhanced ShockBurst pipe address */
    uint8_t hop_table[GHOST_HOP_COUNT]; /* 16 passphrase-derived ISM channels (2..80) */
} ghost_room_profile_t;

/* Little-endian helpers */
uint32_t ghost_load32_le(const uint8_t* p);
void ghost_store32_le(uint8_t* p, uint32_t v);
uint64_t ghost_load64_le(const uint8_t* p);
void ghost_store64_le(uint8_t* p, uint64_t v);

/* RFC 8439 ChaCha20 XOR stream cipher */
void ghost_chacha20_xor(
    const uint8_t key[32],
    const uint8_t nonce[12],
    uint32_t counter,
    const uint8_t* in,
    uint8_t* out,
    size_t len);

/* SipHash-2-4 keyed MAC */
uint64_t ghost_siphash24(const uint8_t key[16], const uint8_t* data, size_t len);

/* Deterministic Room KDF: derives keys, sanitized 5-byte RF address, and 16-channel FHSS table */
void ghost_kdf_room(const char* passphrase, ghost_room_profile_t* out_profile);

/* Constant-time byte comparison */
bool ghost_ct_equal(const uint8_t* a, const uint8_t* b, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* GHOST_CRYPTO_H */
