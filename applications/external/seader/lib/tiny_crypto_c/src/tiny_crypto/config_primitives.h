/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* Single-step KDF, DRBG, tag policies and CRC.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

#ifndef TC_ENABLE_SSKDF
#define TC_ENABLE_SSKDF TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_SSKDF_SHA1_PUBLIC
#define TC_SSKDF_SHA1_PUBLIC TC_ENABLE_SHA1
#endif
#ifndef TC_SSKDF_SHA224_PUBLIC
#define TC_SSKDF_SHA224_PUBLIC TC_ENABLE_SHA224
#endif
#ifndef TC_SSKDF_SHA256_PUBLIC
#define TC_SSKDF_SHA256_PUBLIC TC_ENABLE_SHA256
#endif
#ifndef TC_SSKDF_SHA384_PUBLIC
#define TC_SSKDF_SHA384_PUBLIC TC_ENABLE_SHA384
#endif
#ifndef TC_SSKDF_SHA512_PUBLIC
#define TC_SSKDF_SHA512_PUBLIC TC_ENABLE_SHA512
#endif
#define TC_SSKDF_PUBLIC(hash) (TC_ENABLE_SSKDF && TC_ENABLE_##hash && TC_SSKDF_##hash##_PUBLIC)
#if TC_ENABLE_SSKDF != 0 && TC_ENABLE_SSKDF != 1
#error "TC_ENABLE_SSKDF must be 0 or 1"
#endif
#if TC_ENABLE_SSKDF && !(TC_ENABLE_SHA1 || TC_ENABLE_SHA224 || TC_ENABLE_SHA256 ||                 \
                         TC_ENABLE_SHA384 || TC_ENABLE_SHA512)
#error "Single-step KDF requires an enabled SHA algorithm"
#endif

/* NIST SP 800-90A deterministic random bit generators. Each mechanism is
 * compiled only when TC_ENABLE_DRBG is set. */
#ifndef TC_ENABLE_DRBG
#define TC_ENABLE_DRBG TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_DRBG_ENABLE_HASH
#define TC_DRBG_ENABLE_HASH TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_DRBG_ENABLE_HMAC
#define TC_DRBG_ENABLE_HMAC TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_DRBG_ENABLE_CTR
#define TC_DRBG_ENABLE_CTR TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
/* CTR_DRBG width values 0 through 7 are explicit AES width masks.
 * Value 8 selects the configured dynamic-key widths. */
#ifndef TC_AES_DRBG_CTR_DF_WIDTHS
#define TC_AES_DRBG_CTR_DF_WIDTHS 8
#endif
#ifndef TC_AES_DRBG_CTR_NO_DF_WIDTHS
#define TC_AES_DRBG_CTR_NO_DF_WIDTHS 8
#endif
#if TC_AES_DRBG_CTR_DF_WIDTHS < 0 || TC_AES_DRBG_CTR_DF_WIDTHS > 8 ||                              \
    TC_AES_DRBG_CTR_NO_DF_WIDTHS < 0 || TC_AES_DRBG_CTR_NO_DF_WIDTHS > 8
#error "Invalid CTR_DRBG AES key width mask"
#endif
#define TC_DRBG_CTR_CONFIGURED_WIDTHS (TC_AES_ENABLE_DYNAMIC ? TC_AES_DYNAMIC_WIDTHS : 0)
#define TC_DRBG_CTR_MODE_MASK(mode)                                                                \
  ((TC_ENABLE_DRBG && TC_DRBG_ENABLE_CTR && TC_ENABLE_AES)                                         \
       ? TC_AES_SELECT_WIDTHS(TC_AES_DRBG_CTR_##mode##_WIDTHS, TC_DRBG_CTR_CONFIGURED_WIDTHS)      \
       : 0)
#define TC_DRBG_CTR_WIDTH_MASK (TC_DRBG_CTR_MODE_MASK(DF) | TC_DRBG_CTR_MODE_MASK(NO_DF))
#define TC_DRBG_HAVE_CTR (TC_DRBG_CTR_WIDTH_MASK != 0)
#if (TC_ENABLE_DRBG != 0 && TC_ENABLE_DRBG != 1) ||                                                \
    (TC_DRBG_ENABLE_HASH != 0 && TC_DRBG_ENABLE_HASH != 1) ||                                      \
    (TC_DRBG_ENABLE_HMAC != 0 && TC_DRBG_ENABLE_HMAC != 1) ||                                      \
    (TC_DRBG_ENABLE_CTR != 0 && TC_DRBG_ENABLE_CTR != 1)
#error "DRBG switches must be 0 or 1"
#endif
#ifndef TC_DRBG_HASH_SHA1
#define TC_DRBG_HASH_SHA1 TC_ENABLE_SHA1
#endif
#ifndef TC_DRBG_HASH_SHA224
#define TC_DRBG_HASH_SHA224 TC_ENABLE_SHA224
#endif
#ifndef TC_DRBG_HASH_SHA256
#define TC_DRBG_HASH_SHA256 TC_ENABLE_SHA256
#endif
#ifndef TC_DRBG_HASH_SHA384
#define TC_DRBG_HASH_SHA384 TC_ENABLE_SHA384
#endif
#ifndef TC_DRBG_HASH_SHA512
#define TC_DRBG_HASH_SHA512 TC_ENABLE_SHA512
#endif
#define TC_DRBG_HASH_FOR(hash)                                                                     \
  (TC_ENABLE_DRBG && TC_DRBG_ENABLE_HASH && TC_ENABLE_##hash && TC_DRBG_HASH_##hash)
#define TC_DRBG_HAVE_HASH                                                                          \
  (TC_DRBG_HASH_FOR(SHA1) || TC_DRBG_HASH_FOR(SHA224) || TC_DRBG_HASH_FOR(SHA256) ||               \
   TC_DRBG_HASH_FOR(SHA384) || TC_DRBG_HASH_FOR(SHA512))
#ifndef TC_DRBG_HMAC_SHA1
#define TC_DRBG_HMAC_SHA1 TC_ENABLE_SHA1
#endif
#ifndef TC_DRBG_HMAC_SHA224
#define TC_DRBG_HMAC_SHA224 TC_ENABLE_SHA224
#endif
#ifndef TC_DRBG_HMAC_SHA256
#define TC_DRBG_HMAC_SHA256 TC_ENABLE_SHA256
#endif
#ifndef TC_DRBG_HMAC_SHA384
#define TC_DRBG_HMAC_SHA384 TC_ENABLE_SHA384
#endif
#ifndef TC_DRBG_HMAC_SHA512
#define TC_DRBG_HMAC_SHA512 TC_ENABLE_SHA512
#endif
#define TC_DRBG_HMAC_FOR(hash)                                                                     \
  (TC_ENABLE_DRBG && TC_DRBG_ENABLE_HMAC && TC_ENABLE_##hash && TC_DRBG_HMAC_##hash)
#define TC_DRBG_HAVE_HMAC                                                                          \
  (TC_DRBG_HMAC_FOR(SHA1) || TC_DRBG_HMAC_FOR(SHA224) || TC_DRBG_HMAC_FOR(SHA256) ||               \
   TC_DRBG_HMAC_FOR(SHA384) || TC_DRBG_HMAC_FOR(SHA512))
#if (TC_DRBG_HASH_SHA1 != 0 && TC_DRBG_HASH_SHA1 != 1) ||                                          \
    (TC_DRBG_HASH_SHA224 != 0 && TC_DRBG_HASH_SHA224 != 1) ||                                      \
    (TC_DRBG_HASH_SHA256 != 0 && TC_DRBG_HASH_SHA256 != 1) ||                                      \
    (TC_DRBG_HASH_SHA384 != 0 && TC_DRBG_HASH_SHA384 != 1) ||                                      \
    (TC_DRBG_HASH_SHA512 != 0 && TC_DRBG_HASH_SHA512 != 1) ||                                      \
    (TC_DRBG_HMAC_SHA1 != 0 && TC_DRBG_HMAC_SHA1 != 1) ||                                          \
    (TC_DRBG_HMAC_SHA224 != 0 && TC_DRBG_HMAC_SHA224 != 1) ||                                      \
    (TC_DRBG_HMAC_SHA256 != 0 && TC_DRBG_HMAC_SHA256 != 1) ||                                      \
    (TC_DRBG_HMAC_SHA384 != 0 && TC_DRBG_HMAC_SHA384 != 1) ||                                      \
    (TC_DRBG_HMAC_SHA512 != 0 && TC_DRBG_HMAC_SHA512 != 1)
#error "DRBG digest switches must be 0 or 1"
#endif
/* Largest DRBG entropy input per instantiate or reseed, in bytes, including a
 * nonce drawn from the entropy source. The default covers every mechanism at
 * its full strength. CTR_DRBG with AES-256 needs a 48-byte seed without a
 * derivation function (SP 800-90A Table 3). */
#ifndef TC_DRBG_MAX_ENTROPY_BYTES
#define TC_DRBG_MAX_ENTROPY_BYTES TC_PROFILE_VALUE(64, 64, 64, 64)
#endif
#if TC_ENABLE_DRBG && TC_DRBG_MAX_ENTROPY_BYTES < 48u
#error "TC_DRBG_MAX_ENTROPY_BYTES must hold a CTR_DRBG seed (48 bytes)"
#endif

/* Secret wiping and public argument checks are always enabled. Every final,
 * one-shot and failure path wipes key-dependent state, and every public entry
 * validates its pointers. CPU registers used as round working variables are
 * not wiped. Defining TC_ZEROIZE or TC_STRICT is an error because neither
 * behavior can be disabled.
 * TC_AVR_PROGMEM: keep constant tables in AVR flash. 0 copies them into SRAM.
 */
#if defined(TC_ZEROIZE) || defined(TC_STRICT)
#error "TC_ZEROIZE and TC_STRICT are removed: wiping and argument checks are always on"
#endif
#ifndef TC_AVR_PROGMEM
#define TC_AVR_PROGMEM TC_PROFILE_VALUE(1, 1, 1, 1)
#endif
#if TC_AVR_PROGMEM != 0 && TC_AVR_PROGMEM != 1
#error "TC_AVR_PROGMEM must be 0 or 1"
#endif
/* Minimum tag length in bytes for the default CCM, EAX, AES-CMAC and
 * DES-CMAC entry points. SP 800-38B Appendix A.2 asks for at least 64 bits
 * unless a protocol limits failed verifications. The value may be raised to
 * 16. Protocols with shorter tags call the explicit _short_tag entry points,
 * which take the lengths below this minimum. GCM keeps its SP 800-38D
 * lengths, and the EAX' tag is fixed at 4 bytes by ANSI C12.22. */
#if defined(TC_AES_EAX_MIN_TAG_LEN) || defined(TC_AES_CMAC_MIN_TAG_LEN) ||                         \
    defined(TC_DES_CMAC_MIN_TAG_LEN)
#error "Per-mode minimum tag lengths are removed: set TC_MIN_TAG_LEN or call the _short_tag APIs"
#endif
#ifndef TC_MIN_TAG_LEN
#define TC_MIN_TAG_LEN TC_PROFILE_VALUE(8, 8, 8, 8)
#endif
#if TC_MIN_TAG_LEN < 8 || TC_MIN_TAG_LEN > 16
#error "TC_MIN_TAG_LEN must be in 8..16"
#endif
/* Library-wide floor in bytes for the default one-shot HMAC and verify APIs.
 * RFC 2104 section 5 asks for at least 80 bits and at least half the digest.
 * The floor must be at least 10 bytes, and hash.h raises it to half of each
 * digest (TC_HMAC_MIN_TAG_LEN_FOR). It may not exceed the digest length of
 * any selected public HMAC. */
#ifndef TC_HMAC_MIN_TAG_LEN
#define TC_HMAC_MIN_TAG_LEN TC_PROFILE_VALUE(16, 16, 16, 16)
#endif
#if TC_ENABLE_HMAC && TC_HMAC_MIN_TAG_LEN < 10
#error "TC_HMAC_MIN_TAG_LEN must be at least 10"
#endif
#if ((TC_HMAC_CAN_GENERATE_ONESHOT(SHA1) || TC_HMAC_CAN_VERIFY(SHA1)) &&                           \
     TC_HMAC_MIN_TAG_LEN > 20) ||                                                                  \
    ((TC_HMAC_CAN_GENERATE_ONESHOT(SHA224) || TC_HMAC_CAN_VERIFY(SHA224)) &&                       \
     TC_HMAC_MIN_TAG_LEN > 28) ||                                                                  \
    ((TC_HMAC_CAN_GENERATE_ONESHOT(SHA256) || TC_HMAC_CAN_VERIFY(SHA256)) &&                       \
     TC_HMAC_MIN_TAG_LEN > 32) ||                                                                  \
    ((TC_HMAC_CAN_GENERATE_ONESHOT(SHA384) || TC_HMAC_CAN_VERIFY(SHA384)) &&                       \
     TC_HMAC_MIN_TAG_LEN > 48) ||                                                                  \
    ((TC_HMAC_CAN_GENERATE_ONESHOT(SHA512) || TC_HMAC_CAN_VERIFY(SHA512)) &&                       \
     TC_HMAC_MIN_TAG_LEN > 64)
#error "TC_HMAC_MIN_TAG_LEN must be at least 10 and at most every enabled public HMAC digest length"
#endif

#ifndef TC_CRC_ENABLE_16
#define TC_CRC_ENABLE_16 TC_ENABLE_CRC
#endif
#ifndef TC_CRC_ENABLE_32
#define TC_CRC_ENABLE_32 TC_ENABLE_CRC
#endif
#if (TC_CRC_ENABLE_16 != 0 && TC_CRC_ENABLE_16 != 1) ||                                            \
    (TC_CRC_ENABLE_32 != 0 && TC_CRC_ENABLE_32 != 1)
#error "CRC switches must be 0 or 1"
#endif
#if (TC_CRC_ENABLE_16 || TC_CRC_ENABLE_32) && !TC_ENABLE_CRC
#error "CRC variants require TC_ENABLE_CRC"
#endif

#endif
