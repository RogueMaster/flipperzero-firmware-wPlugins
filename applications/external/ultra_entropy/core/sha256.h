/*
 * SHA-256 (FIPS 180-4) and HMAC-SHA-256 (FIPS 198-1).
 * The firmware links mbedtls, but does not export its SHA-256 to apps,
 * so the app carries its own. Pure C, no firmware dependencies.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#define SHA256_DIGEST_SIZE 32
#define SHA256_BLOCK_SIZE  64

typedef struct {
    uint32_t h[8];
    uint64_t total_len;
    uint8_t buf[SHA256_BLOCK_SIZE];
    uint32_t buf_len;
} Sha256;

void sha256_init(Sha256* ctx);
void sha256_update(Sha256* ctx, const void* data, size_t len);
/* Writes the digest and wipes the context. */
void sha256_final(Sha256* ctx, uint8_t out[SHA256_DIGEST_SIZE]);
void sha256(const void* data, size_t len, uint8_t out[SHA256_DIGEST_SIZE]);

typedef struct {
    Sha256 inner;
    Sha256 outer;
} HmacSha256;

void hmac_sha256_init(HmacSha256* ctx, const uint8_t* key, size_t key_len);
void hmac_sha256_update(HmacSha256* ctx, const void* data, size_t len);
/* Writes the MAC and wipes the context. */
void hmac_sha256_final(HmacSha256* ctx, uint8_t out[SHA256_DIGEST_SIZE]);
void hmac_sha256(
    const uint8_t* key,
    size_t key_len,
    const void* data,
    size_t len,
    uint8_t out[SHA256_DIGEST_SIZE]);

/* memset that the compiler may not drop. */
void ue_memzero(void* p, size_t len);
