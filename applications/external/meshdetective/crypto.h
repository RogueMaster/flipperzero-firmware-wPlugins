/* Small SHA-256, HMAC and AES-128 decryption for reading channel messages. Plain C. */
#pragma once

#include <stddef.h>
#include <stdint.h>

void sha256(const uint8_t* data, size_t len, uint8_t out[32]);
/* HMAC-SHA256; key_len <= 64, len <= 256 */
void hmac_sha256(
    const uint8_t* key,
    size_t key_len,
    const uint8_t* data,
    size_t len,
    uint8_t out[32]);
/* AES-128 ECB in place; len is a multiple of 16 */
void aes128_decrypt(const uint8_t key[16], uint8_t* data, size_t len);
