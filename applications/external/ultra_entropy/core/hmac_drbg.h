/*
 * HMAC_DRBG with SHA-256, NIST SP 800-90A Rev. 1, section 10.1.2.
 * No prediction resistance flag: the generator layer reseeds from the
 * entropy pool whenever a fresh full-entropy block is available.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HMAC_DRBG_MAX_REQUEST_BYTES 65536u /* 2^19 bits */
#define HMAC_DRBG_RESEED_INTERVAL   (1ull << 48)

typedef struct {
    uint8_t key[32];
    uint8_t v[32];
    uint64_t reseed_counter;
    bool instantiated;
} HmacDrbg;

void hmac_drbg_instantiate(
    HmacDrbg* d,
    const uint8_t* entropy,
    size_t entropy_len,
    const uint8_t* nonce,
    size_t nonce_len,
    const uint8_t* personalization,
    size_t personalization_len);

void hmac_drbg_reseed(
    HmacDrbg* d,
    const uint8_t* entropy,
    size_t entropy_len,
    const uint8_t* additional,
    size_t additional_len);

/* Returns false (and writes nothing) if not instantiated, if a reseed is
 * required, or if out_len exceeds HMAC_DRBG_MAX_REQUEST_BYTES. */
bool hmac_drbg_generate(
    HmacDrbg* d,
    uint8_t* out,
    size_t out_len,
    const uint8_t* additional,
    size_t additional_len);

void hmac_drbg_wipe(HmacDrbg* d);
