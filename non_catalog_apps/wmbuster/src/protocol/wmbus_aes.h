#pragma once
/*
 * AES-128 helpers for wM-Bus / OMS encryption modes.
 *
 *   Mode 5 (TPL): AES-128-CBC, IV = M(2) || A(6) || AccessNo x 8
 *   Mode 7 (TPL): AES-128-CBC, IV = 0, key = Kenc derived from the
 *                 meter key by AES-CMAC (OMS Vol.2 v4, KDF selection 1)
 *   ELL (CI 0x8D, security 1): AES-128-CTR,
 *                 IV = M(2) || A(6) || CC || SN(4) || FN(2)=0 || BC=0
 *
 * Pure software AES-128 (FIPS-197). The Flipper's `furi_hal_crypto`
 * engine only takes 32-byte (AES-256) keys and mbedtls is not exported
 * to apps, so neither can run the AES-128 that wM-Bus uses. The same
 * code runs on the device and in the host tests.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    uint16_t m_field;
    uint8_t a_field[8]; /* ID(4) Ver(1) Type(1) AccessNo(1) reserved(1) */
    uint8_t access_no;
} WmbusCryptoIvCtx;

/* Encrypt / decrypt one 16-byte block (FIPS-197). `in` and `out` may
 * alias. Exposed for the known-answer tests. */
void wmbus_aes128_encrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]);
void wmbus_aes128_decrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]);

/* Build the 16-byte IV for Mode 5 (CBC). */
void wmbus_aes_build_iv5(const WmbusCryptoIvCtx* ctx, uint8_t iv[16]);

/* AES-128-CBC decrypt `in` of length `len` (must be a multiple of 16)
 * into `out`. `in` and `out` must not alias. */
bool wmbus_aes_cbc_decrypt(
    const uint8_t key[16],
    const uint8_t iv[16],
    const uint8_t* in,
    size_t len,
    uint8_t* out);

/* AES-128-CTR: XOR `len` bytes of `in` with the keystream that starts
 * at counter block `iv` into `out` (encrypt and decrypt are the same
 * operation). The counter is incremented as one big-endian 128-bit
 * number, as wmbusmeters' `incrementIV` does. `in` and `out` may alias. */
void wmbus_aes_ctr_xor(
    const uint8_t key[16],
    const uint8_t iv[16],
    const uint8_t* in,
    size_t len,
    uint8_t* out);

/* Build the ELL AES-CTR initial counter block (EN 13757-4 §13.2.11,
 * wmbusmeters `decrypt_ELL_AES_CTR`). `m` is the link-layer M field,
 * `a` the 6 link-layer address bytes in wire order (ID4 Ver Type),
 * `sn` the 4 session-number bytes in wire order. The H (0x10) and
 * R (0x02) bits of CC are cleared. */
void wmbus_ell_build_iv(
    uint16_t m,
    const uint8_t a[6],
    uint8_t cc,
    const uint8_t sn[4],
    uint8_t iv[16]);

/* Verify the OMS plaintext prefix `0x2F 0x2F` to detect a successful
 * decryption. */
bool wmbus_aes_verify_2f2f(const uint8_t* plain, size_t len);

/* AES-CMAC (RFC 4493) of `len` bytes of `msg` under `key`. */
void wmbus_aes_cmac(const uint8_t key[16], const uint8_t* msg, size_t len, uint8_t mac[16]);

/* Derivation constants for `wmbus_aes_kdf_oms`. */
#define WMBUS_KDF_KENC_FROM_METER 0x00
#define WMBUS_KDF_KMAC_FROM_METER 0x01

/* OMS key derivation (KDF selection 1): the 16-byte CMAC under `master`
 * of DC || counter(4) || id(4) || 0x07 x 7. `counter` is the AFL message
 * counter and `id` the meter ID, both in wire order. */
void wmbus_aes_kdf_oms(
    const uint8_t master[16],
    uint8_t dc,
    const uint8_t counter[4],
    const uint8_t id[4],
    uint8_t out[16]);
