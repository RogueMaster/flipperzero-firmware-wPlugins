/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include <tiny_crypto/common.h>
#include <string.h>

#define TC_PROBE_BYTES(a)  ((TC_bytes){(a), sizeof(a)})
#define TC_PROBE_BUFFER(a) ((TC_buffer){(a), sizeof(a)})

#if defined(TC_PRESET_NONE)
static inline TC_status tc_probe(void) {
    static const uint8_t left[] = {0x01, 0x02};
    static const uint8_t right[] = {0x01, 0x02};
    return TC_ct_equal(TC_PROBE_BYTES(left), TC_PROBE_BYTES(right));
}
#elif defined(TC_PRESET_P256_VERIFY)
#include <tiny_crypto/ec.h>

static inline TC_status tc_probe(void) {
    /* RFC 6979 Appendix A.2.5, SHA-256 of "sample". */
    static const uint8_t public_key[] = {
        0x04, 0x60, 0xfe, 0xd4, 0xba, 0x25, 0x5a, 0x9d, 0x31, 0xc9, 0x61, 0xeb, 0x74,
        0xc6, 0x35, 0x6d, 0x68, 0xc0, 0x49, 0xb8, 0x92, 0x3b, 0x61, 0xfa, 0x6c, 0xe6,
        0x69, 0x62, 0x2e, 0x60, 0xf2, 0x9f, 0xb6, 0x79, 0x03, 0xfe, 0x10, 0x08, 0xb8,
        0xbc, 0x99, 0xa4, 0x1a, 0xe9, 0xe9, 0x56, 0x28, 0xbc, 0x64, 0xf2, 0xf1, 0xb2,
        0x0c, 0x2d, 0x7e, 0x9f, 0x51, 0x77, 0xa3, 0xc2, 0x94, 0xd4, 0x46, 0x22, 0x99};
    static const uint8_t digest[] = {0xaf, 0x2b, 0xdb, 0xe1, 0xaa, 0x9b, 0x6e, 0xc1,
                                     0xe2, 0xad, 0xe1, 0xd6, 0x94, 0xf4, 0x1f, 0xc7,
                                     0x1a, 0x83, 0x1d, 0x02, 0x68, 0xe9, 0x89, 0x15,
                                     0x62, 0x11, 0x3d, 0x8a, 0x62, 0xad, 0xd1, 0xbf};
    static const uint8_t signature[] = {0xef, 0xd4, 0x8b, 0x2a, 0xac, 0xb6, 0xa8, 0xfd, 0x11, 0x40,
                                        0xdd, 0x9c, 0xd4, 0x5e, 0x81, 0xd6, 0x9d, 0x2c, 0x87, 0x7b,
                                        0x56, 0xaa, 0xf9, 0x91, 0xc3, 0x4d, 0x0e, 0xa8, 0x4e, 0xaf,
                                        0x37, 0x16, 0xf7, 0xcb, 0x1c, 0x94, 0x2d, 0x65, 0x7c, 0x41,
                                        0xd4, 0x36, 0xc7, 0xa1, 0xb6, 0xe2, 0x9f, 0x65, 0xf3, 0xe9,
                                        0x00, 0xdb, 0xb9, 0xaf, 0xf4, 0x06, 0x4d, 0xc4, 0xab, 0x2f,
                                        0x84, 0x3a, 0xcd, 0xa8};

    TC_ECDSA_workspace workspace;
    TC_work_budget work = {TC_EC_operation_work(TC_EC_P256, TC_EC_OPERATION_VERIFY)};
    return TC_ECDSA_verify_digest(
        TC_EC_P256,
        TC_PROBE_BYTES(public_key),
        TC_PROBE_BYTES(digest),
        TC_PROBE_BYTES(signature),
        &workspace,
        &work);
}
#elif defined(TC_PRESET_HKDF_SHA256)
#include <tiny_crypto/hkdf.h>

static inline TC_status tc_probe(void) {
    /* RFC 5869 Appendix A.1. */
    uint8_t ikm[22];
    static const uint8_t salt[] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c};
    static const uint8_t info[] = {0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9};
    static const uint8_t expected[42] = {0x3c, 0xb2, 0x5f, 0x25, 0xfa, 0xac, 0xd5, 0x7a, 0x90,
                                         0x43, 0x4f, 0x64, 0xd0, 0x36, 0x2f, 0x2a, 0x2d, 0x2d,
                                         0x0a, 0x90, 0xcf, 0x1a, 0x5a, 0x4c, 0x5d, 0xb0, 0x2d,
                                         0x56, 0xec, 0xc4, 0xc5, 0xbf, 0x34, 0x00, 0x72, 0x08,
                                         0xd5, 0xb8, 0x87, 0x18, 0x58, 0x65};
    uint8_t key[sizeof expected];
    memset(ikm, 0x0b, sizeof ikm);
    const TC_bytes secret = TC_PROBE_BYTES(ikm);
    TC_status status = TC_HKDF_SHA256_derive(
        TC_PROBE_BYTES(salt), &secret, 1, TC_PROBE_BYTES(info), TC_PROBE_BUFFER(key));
    if(status == TC_OK) status = TC_ct_equal(TC_PROBE_BYTES(key), TC_PROBE_BYTES(expected));
    TC_secure_zero(key, sizeof key);
    TC_secure_zero(ikm, sizeof ikm);
    return status;
}
#elif defined(TC_PRESET_PBKDF2_SHA512)
#include <tiny_crypto/pbkdf2.h>

static inline TC_status tc_probe(void) {
    /* Match the two-block SHA-512 vector in tests/kdf/pbkdf2_test.c. */
    static const uint8_t password[] = "password";
    static const uint8_t salt[] = "salt";
    static const uint8_t expected[] = {0xe1, 0xd9, 0xc1, 0x6a, 0xa6, 0x81, 0x70, 0x8a, 0x45, 0xf5,
                                       0xc7, 0xc4, 0xe2, 0x15, 0xce, 0xb6, 0x6e, 0x01, 0x1a, 0x2e,
                                       0x9f, 0x00, 0x40, 0x71, 0x3f, 0x18, 0xae, 0xfd, 0xb8, 0x66,
                                       0xd5, 0x3c, 0xf7, 0x6c, 0xab, 0x28, 0x68, 0xa3, 0x9b, 0x9f,
                                       0x78, 0x40, 0xed, 0xce, 0x4f, 0xef, 0x5a, 0x82, 0xbe, 0x67,
                                       0x33, 0x5c, 0x77, 0xa6, 0x06, 0x8e, 0x04, 0x11, 0x27, 0x54,
                                       0xf2, 0x7c, 0xcf, 0x4e, 0x47, 0x3e, 0x31, 0x1a, 0xd8};
    uint8_t output[sizeof expected];
    TC_status status = TC_PBKDF2_HMAC_SHA512_derive_bounded(
        (TC_bytes){password, sizeof password - 1},
        (TC_bytes){salt, sizeof salt - 1},
        2,
        4,
        TC_PROBE_BUFFER(output));
    if(status == TC_OK) status = TC_ct_equal(TC_PROBE_BYTES(output), TC_PROBE_BYTES(expected));
    TC_secure_zero(output, sizeof output);
    return status;
}
#elif defined(TC_PRESET_CHACHA20) || defined(TC_PRESET_SALSA20)
#include <tiny_crypto/stream.h>

static inline TC_status tc_probe(void) {
    uint8_t block[64] = {0};
#if defined(TC_PRESET_CHACHA20)
    /* RFC 8439 section 2.3.2. */
    static const uint8_t key[] = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a,
                                  0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15,
                                  0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f};
    static const uint8_t nonce[] = {0, 0, 0, 9, 0, 0, 0, 0x4a, 0, 0, 0, 0};
    static const uint8_t expected[] = {0x10, 0xf1, 0xe7, 0xe4, 0xd1, 0x3b, 0x59, 0x15, 0x50, 0x0f,
                                       0xdd, 0x1f, 0xa3, 0x20, 0x71, 0xc4, 0xc7, 0xd1, 0xf4, 0xc7,
                                       0x33, 0xc0, 0x68, 0x03, 0x04, 0x22, 0xaa, 0x9a, 0xc3, 0xd4,
                                       0x6c, 0x4e, 0xd2, 0x82, 0x64, 0x46, 0x07, 0x9f, 0xaa, 0x09,
                                       0x14, 0xc2, 0xd7, 0x05, 0xd9, 0x8b, 0x02, 0xa2, 0xb5, 0x12,
                                       0x9c, 0xd1, 0xde, 0x16, 0x4e, 0xb9, 0xcb, 0xd0, 0x83, 0xe8,
                                       0xa2, 0x50, 0x3c, 0x4e};
    struct TC_ChaCha20_ctx ctx;
    TC_status status = TC_ChaCha20_init(&ctx, TC_PROBE_BYTES(key), TC_PROBE_BYTES(nonce), 1);
    if(status == TC_OK) status = TC_ChaCha20_xor(&ctx, TC_PROBE_BUFFER(block));
    TC_ChaCha20_ctx_clear(&ctx);
#else
    /* Salsa20 specification section 9, 32-byte key. */
    static const uint8_t key[] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b,
                                  0x0c, 0x0d, 0x0e, 0x0f, 0x10, 0xc9, 0xca, 0xcb, 0xcc, 0xcd, 0xce,
                                  0xcf, 0xd0, 0xd1, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8};
    static const uint8_t nonce[] = {101, 102, 103, 104, 105, 106, 107, 108};
    static const uint8_t expected[] = {0x45, 0x25, 0x44, 0x27, 0x29, 0x0f, 0x6b, 0xc1, 0xff, 0x8b,
                                       0x7a, 0x06, 0xaa, 0xe9, 0xd9, 0x62, 0x59, 0x90, 0xb6, 0x6a,
                                       0x15, 0x33, 0xc8, 0x41, 0xef, 0x31, 0xde, 0x22, 0xd7, 0x72,
                                       0x28, 0x7e, 0x68, 0xc5, 0x07, 0xe1, 0xc5, 0x99, 0x1f, 0x02,
                                       0x66, 0x4e, 0x4c, 0xb0, 0x54, 0xf5, 0xf6, 0xb8, 0xb1, 0xa0,
                                       0x85, 0x82, 0x06, 0x48, 0x95, 0x77, 0xc0, 0xc3, 0x84, 0xec,
                                       0xea, 0x67, 0xf6, 0x4a};
    struct TC_Salsa20_ctx ctx;
    TC_status status = TC_Salsa20_init(
        &ctx, TC_PROBE_BYTES(key), TC_PROBE_BYTES(nonce), UINT64_C(0x74737271706f6e6d));
    if(status == TC_OK) status = TC_Salsa20_xor(&ctx, TC_PROBE_BUFFER(block));
    TC_Salsa20_ctx_clear(&ctx);
#endif
    if(status == TC_OK) status = TC_ct_equal(TC_PROBE_BYTES(block), TC_PROBE_BYTES(expected));
    TC_secure_zero(block, sizeof block);
    return status;
}
#elif defined(TC_PRESET_BLAKE2)
#include <tiny_crypto/blake2.h>

static inline TC_status tc_probe(void) {
    /* RFC 7693 appendices A and B. Reuse storage for the two independent digests. */
    static const uint8_t message[] = {'a', 'b', 'c'};
    static const uint8_t wide[] = {0xba, 0x80, 0xa5, 0x3f, 0x98, 0x1c, 0x4d, 0x0d, 0x6a, 0x27,
                                   0x97, 0xb6, 0x9f, 0x12, 0xf6, 0xe9, 0x4c, 0x21, 0x2f, 0x14,
                                   0x68, 0x5a, 0xc4, 0xb7, 0x4b, 0x12, 0xbb, 0x6f, 0xdb, 0xff,
                                   0xa2, 0xd1, 0x7d, 0x87, 0xc5, 0x39, 0x2a, 0xab, 0x79, 0x2d,
                                   0xc2, 0x52, 0xd5, 0xde, 0x45, 0x33, 0xcc, 0x95, 0x18, 0xd3,
                                   0x8a, 0xa8, 0xdb, 0xf1, 0x92, 0x5a, 0xb9, 0x23, 0x86, 0xed,
                                   0xd4, 0x00, 0x99, 0x23};
    static const uint8_t narrow[] = {0x50, 0x8c, 0x5e, 0x8c, 0x32, 0x7c, 0x14, 0xe2,
                                     0xe1, 0xa7, 0x2b, 0xa3, 0x4e, 0xeb, 0x45, 0x2f,
                                     0x37, 0x45, 0x8b, 0x20, 0x9e, 0xd6, 0x3a, 0x29,
                                     0x4d, 0x99, 0x9b, 0x4c, 0x86, 0x67, 0x59, 0x82};
    union {
        struct TC_BLAKE2B_ctx b;
        struct TC_BLAKE2S_ctx s;
    } ctx;
    uint8_t out[sizeof wide];
    const TC_bytes empty = {NULL, 0};
    if(TC_BLAKE2B_init(&ctx.b, sizeof wide, empty) != TC_OK ||
       TC_BLAKE2B_update(&ctx.b, TC_PROBE_BYTES(message)) != TC_OK ||
       TC_BLAKE2B_final(&ctx.b, TC_PROBE_BUFFER(out)) != TC_OK ||
       TC_ct_equal(TC_PROBE_BYTES(out), TC_PROBE_BYTES(wide)) != TC_OK) {
        TC_BLAKE2B_ctx_clear(&ctx.b);
        return TC_ERROR;
    }
    if(TC_BLAKE2S_init(&ctx.s, sizeof narrow, empty) != TC_OK ||
       TC_BLAKE2S_update(&ctx.s, TC_PROBE_BYTES(message)) != TC_OK ||
       TC_BLAKE2S_final(&ctx.s, (TC_buffer){out, sizeof narrow}) != TC_OK) {
        TC_BLAKE2S_ctx_clear(&ctx.s);
        return TC_ERROR;
    }
    return TC_ct_equal((TC_bytes){out, sizeof narrow}, TC_PROBE_BYTES(narrow));
}
#elif defined(TC_PRESET_SHA1_HMAC) || defined(TC_PRESET_SHA256_HMAC) || \
    defined(TC_PRESET_SHA512_HMAC)
#include <tiny_crypto/hash.h>

static inline TC_status tc_probe(void) {
    /* RFC 2202 and RFC 4231 test case 2. */
    static const uint8_t text[] = "what do ya want for nothing?";
    static const uint8_t secret[] = "Jefe";
    const TC_bytes message = {text, sizeof text - 1};
    const TC_bytes key = {secret, sizeof secret - 1};
#if defined(TC_PRESET_SHA1_HMAC)
    static const uint8_t digest[] = {0x8f, 0x82, 0x03, 0x94, 0xf9, 0x53, 0x35, 0x18, 0x20, 0x45,
                                     0xda, 0x24, 0xf3, 0x4d, 0xe5, 0x2b, 0xf8, 0xbc, 0x34, 0x32};
    static const uint8_t tag[] = {0xef, 0xfc, 0xdf, 0x6a, 0xe5, 0xeb, 0x2f, 0xa2, 0xd2, 0x74,
                                  0x16, 0xd5, 0xf1, 0x84, 0xdf, 0x9c, 0x25, 0x9a, 0x7c, 0x79};
#define TC_PROBE_HASH   TC_SHA1_digest
#define TC_PROBE_MAC    TC_HMAC_SHA1_digest
#define TC_PROBE_VERIFY TC_HMAC_SHA1_verify
#elif defined(TC_PRESET_SHA512_HMAC)
    static const uint8_t digest[] = {0xa3, 0xad, 0xca, 0x3c, 0x9c, 0x1e, 0x45, 0xb3, 0x9e, 0xf5,
                                     0x1b, 0x07, 0x03, 0x69, 0x2e, 0x09, 0xab, 0x3a, 0x20, 0x40,
                                     0x4d, 0xd7, 0x61, 0x75, 0x37, 0x14, 0x47, 0x20, 0xf3, 0x5e,
                                     0x30, 0x4e, 0x89, 0xe5, 0x30, 0xdb, 0x6d, 0xb9, 0xde, 0xb5,
                                     0x0f, 0x8b, 0x33, 0xe3, 0x8d, 0x95, 0x1f, 0x2f, 0xfc, 0x97,
                                     0x30, 0x85, 0xb7, 0xf0, 0xcc, 0xb1, 0x11, 0x78, 0x79, 0x9d,
                                     0x11, 0x34, 0x81, 0xf2};
    static const uint8_t tag[] = {0x16, 0x4b, 0x7a, 0x7b, 0xfc, 0xf8, 0x19, 0xe2, 0xe3, 0x95, 0xfb,
                                  0xe7, 0x3b, 0x56, 0xe0, 0xa3, 0x87, 0xbd, 0x64, 0x22, 0x2e, 0x83,
                                  0x1f, 0xd6, 0x10, 0x27, 0x0c, 0xd7, 0xea, 0x25, 0x05, 0x54, 0x97,
                                  0x58, 0xbf, 0x75, 0xc0, 0x5a, 0x99, 0x4a, 0x6d, 0x03, 0x4f, 0x65,
                                  0xf8, 0xf0, 0xe6, 0xfd, 0xca, 0xea, 0xb1, 0xa3, 0x4d, 0x4a, 0x6b,
                                  0x4b, 0x63, 0x6e, 0x07, 0x0a, 0x38, 0xbc, 0xe7, 0x37};
#define TC_PROBE_HASH   TC_SHA512_digest
#define TC_PROBE_MAC    TC_HMAC_SHA512_digest
#define TC_PROBE_VERIFY TC_HMAC_SHA512_verify
#else
    static const uint8_t digest[] = {0xb3, 0x81, 0xe7, 0xfe, 0xc6, 0x53, 0xfc, 0x3a,
                                     0xb9, 0xb1, 0x78, 0x27, 0x23, 0x66, 0xb8, 0xac,
                                     0x87, 0xfe, 0xd8, 0xd3, 0x1c, 0xb2, 0x5e, 0xd1,
                                     0xd0, 0xe1, 0xf3, 0x31, 0x86, 0x44, 0xc8, 0x9c};
    static const uint8_t tag[] = {0x5b, 0xdc, 0xc1, 0x46, 0xbf, 0x60, 0x75, 0x4e, 0x6a, 0x04, 0x24,
                                  0x26, 0x08, 0x95, 0x75, 0xc7, 0x5a, 0x00, 0x3f, 0x08, 0x9d, 0x27,
                                  0x39, 0x83, 0x9d, 0xec, 0x58, 0xb9, 0x64, 0xec, 0x38, 0x43};
#define TC_PROBE_HASH   TC_SHA256_digest
#define TC_PROBE_MAC    TC_HMAC_SHA256_digest
#define TC_PROBE_VERIFY TC_HMAC_SHA256_verify

#endif
    uint8_t out[sizeof digest];
    if(TC_PROBE_HASH(message, out) != TC_OK ||
       TC_ct_equal(TC_PROBE_BYTES(out), TC_PROBE_BYTES(digest)) != TC_OK ||
       TC_PROBE_MAC(key, message, TC_PROBE_BUFFER(out)) != TC_OK ||
       TC_ct_equal(TC_PROBE_BYTES(out), TC_PROBE_BYTES(tag)) != TC_OK)
        return TC_ERROR;
    return TC_PROBE_VERIFY(key, message, TC_PROBE_BYTES(tag));
#undef TC_PROBE_HASH
#undef TC_PROBE_MAC
#undef TC_PROBE_VERIFY
}
#else
#if defined(TC_PRESET_3DES_CBC) || defined(TC_PRESET_DESFIRE)
#include <tiny_crypto/des.h>
static inline TC_status tc_probe_des(struct TC_DES_ctx* ctx) {
    static const uint8_t key[] = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                                  0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
                                  0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17};
    static const uint8_t ciphertext[] = {
        0x58,
        0xed,
        0x24,
        0x8f,
        0x77,
        0xf6,
        0xb1,
        0x9e,
        0x47,
        0xd9,
        0xb7,
        0x4a,
        0x4f,
        0x5a,
        0xe6,
        0x6d};

    static const uint8_t zero[16] = {0};
    uint8_t data[16] = {0};
    const TC_buffer blocks = TC_PROBE_BUFFER(data);
    const TC_bytes iv = {key, 8};
    TC_status status = TC_ERROR;
    if(TC_DES_init(ctx, TC_PROBE_BYTES(key)) != TC_OK || TC_DES_set_iv(ctx, iv) != TC_OK ||
       TC_DES_CBC_encrypt(ctx, blocks) != TC_OK ||
       TC_ct_equal(TC_PROBE_BYTES(data), TC_PROBE_BYTES(ciphertext)) != TC_OK ||
       TC_DES_set_iv(ctx, iv) != TC_OK || TC_DES_CBC_decrypt(ctx, blocks) != TC_OK ||
       TC_ct_equal(TC_PROBE_BYTES(data), TC_PROBE_BYTES(zero)) != TC_OK)
        goto done;
#if defined(TC_PRESET_DESFIRE)
    const TC_buffer block = {data, 8};
    if(TC_DES_init(ctx, (TC_bytes){key, 8}) != TC_OK || TC_DES_ECB_encrypt(ctx, block) != TC_OK ||
       TC_DES_ECB_decrypt(ctx, block) != TC_OK || TC_DES_init(ctx, (TC_bytes){key, 16}) != TC_OK ||
       TC_DES_set_iv(ctx, iv) != TC_OK || TC_DES_CBC_encrypt_inverse(ctx, blocks) != TC_OK ||
       TC_DES_set_iv(ctx, iv) != TC_OK || TC_DES_CBC_decrypt_inverse(ctx, blocks) != TC_OK ||
       TC_ct_equal(TC_PROBE_BYTES(data), TC_PROBE_BYTES(zero)) != TC_OK)
        goto done;
#endif
    status = TC_OK;
done:
    TC_DES_ctx_clear(ctx);
    return status;
}
#endif
#if defined(TC_PRESET_AES128_CMAC) || defined(TC_PRESET_DESFIRE) || \
    defined(TC_PRESET_AES128_CBC) || defined(TC_PRESET_AES128_ECB)
#include <tiny_crypto/aes.h>
static inline TC_status tc_probe(void) {
    /* NIST SP 800-38A F.1.1 and F.2.1, RFC 4493 example 2. */
    static const uint8_t key[] = {
        0x2b,
        0x7e,
        0x15,
        0x16,
        0x28,
        0xae,
        0xd2,
        0xa6,
        0xab,
        0xf7,
        0x15,
        0x88,
        0x09,
        0xcf,
        0x4f,
        0x3c};
    static const uint8_t message[] = {
        0x6b,
        0xc1,
        0xbe,
        0xe2,
        0x2e,
        0x40,
        0x9f,
        0x96,
        0xe9,
        0x3d,
        0x7e,
        0x11,
        0x73,
        0x93,
        0x17,
        0x2a};

    uint8_t data[16];
#if TC_AES_SBOX_RUNTIME_TABLES
    TC_AES_init_sbox();
#endif
#if defined(TC_PRESET_AES128_CMAC)
    static const uint8_t tag[] = {
        0x07,
        0x0a,
        0x16,
        0xb4,
        0x6b,
        0x4d,
        0x41,
        0x44,
        0xf7,
        0x9b,
        0xdd,
        0x9d,
        0xd0,
        0x4a,
        0x28,
        0x7c};

    if(TC_AES_CMAC(TC_PROBE_BYTES(key), TC_PROBE_BYTES(message), TC_PROBE_BUFFER(data)) != TC_OK ||
       TC_ct_equal(TC_PROBE_BYTES(data), TC_PROBE_BYTES(tag)) != TC_OK)
        return TC_ERROR;
    return TC_AES_CMAC_verify(TC_PROBE_BYTES(key), TC_PROBE_BYTES(message), TC_PROBE_BYTES(tag));
#elif defined(TC_PRESET_AES128_ECB)
    static const uint8_t ciphertext[] = {
        0x3a,
        0xd7,
        0x7b,
        0xb4,
        0x0d,
        0x7a,
        0x36,
        0x60,
        0xa8,
        0x9e,
        0xca,
        0xf3,
        0x24,
        0x66,
        0xef,
        0x97};
    struct TC_AES_key_ctx ctx;
    memcpy(data, message, sizeof data);
    const int valid = TC_AES_key_init(&ctx, TC_PROBE_BYTES(key)) == TC_OK &&
                      TC_AES_ECB_encrypt(&ctx, TC_PROBE_BUFFER(data)) == TC_OK &&
                      TC_ct_equal(TC_PROBE_BYTES(data), TC_PROBE_BYTES(ciphertext)) == TC_OK &&
                      TC_AES_ECB_decrypt(&ctx, TC_PROBE_BUFFER(data)) == TC_OK &&
                      TC_ct_equal(TC_PROBE_BYTES(data), TC_PROBE_BYTES(message)) == TC_OK;
    TC_AES_key_ctx_clear(&ctx);
    return valid ? TC_OK : TC_ERROR;
#else
    static const uint8_t iv[] = {
        0x00,
        0x01,
        0x02,
        0x03,
        0x04,
        0x05,
        0x06,
        0x07,
        0x08,
        0x09,
        0x0a,
        0x0b,
        0x0c,
        0x0d,
        0x0e,
        0x0f};
    static const uint8_t ciphertext[] = {
        0x76,
        0x49,
        0xab,
        0xac,
        0x81,
        0x19,
        0xb2,
        0x46,
        0xce,
        0xe9,
        0x8e,
        0x9b,
        0x12,
        0xe9,
        0x19,
        0x7d};

    /* AES and DES run sequentially, so they can share the larger schedule. */
    union {
        struct TC_AES_ctx aes;
#if defined(TC_PRESET_DESFIRE)
        struct TC_DES_ctx des;
#endif
    } ctx;
    memcpy(data, message, sizeof data);
    const int valid = TC_AES_init(&ctx.aes, TC_PROBE_BYTES(key)) == TC_OK &&
                      TC_AES_set_iv(&ctx.aes, TC_PROBE_BYTES(iv)) == TC_OK &&
                      TC_AES_CBC_encrypt(&ctx.aes, TC_PROBE_BUFFER(data)) == TC_OK &&
                      TC_ct_equal(TC_PROBE_BYTES(data), TC_PROBE_BYTES(ciphertext)) == TC_OK &&
                      TC_AES_set_iv(&ctx.aes, TC_PROBE_BYTES(iv)) == TC_OK &&
                      TC_AES_CBC_decrypt(&ctx.aes, TC_PROBE_BUFFER(data)) == TC_OK &&
                      TC_ct_equal(TC_PROBE_BYTES(data), TC_PROBE_BYTES(message)) == TC_OK;
    TC_AES_ctx_clear(&ctx.aes);
#if defined(TC_PRESET_DESFIRE)
    return valid ? tc_probe_des(&ctx.des) : TC_ERROR;
#else
    return valid ? TC_OK : TC_ERROR;
#endif
#endif
}
#elif defined(TC_PRESET_3DES_CBC)
static inline TC_status tc_probe(void) {
    struct TC_DES_ctx ctx;
    return tc_probe_des(&ctx);
}
#else
#error "Choose a supported Flipper crypto preset"
#endif
#endif

#undef TC_PROBE_BYTES
#undef TC_PROBE_BUFFER
