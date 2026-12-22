/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* Algorithm selection, digest interfaces and HMAC.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

/* Algorithm selection. Disabled translation units can be omitted entirely by
 * CMake, while these values also gate the umbrella headers. */
#ifndef TC_ENABLE_AES
#define TC_ENABLE_AES TC_PROFILE_VALUE(1, 1, 1, 1)
#endif
#ifndef TC_ENABLE_DES
#define TC_ENABLE_DES TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_SHA1
#define TC_ENABLE_SHA1 TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_SHA224
#define TC_ENABLE_SHA224 TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_SHA256
#define TC_ENABLE_SHA256 TC_PROFILE_VALUE(1, 1, 1, 1)
#endif
#ifndef TC_ENABLE_SHA384
#define TC_ENABLE_SHA384 TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_SHA512
#define TC_ENABLE_SHA512 TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_SHA1_PUBLIC
#define TC_SHA1_PUBLIC TC_ENABLE_SHA1
#endif
#ifndef TC_SHA1_PUBLIC_ONESHOT
#define TC_SHA1_PUBLIC_ONESHOT TC_SHA1_PUBLIC
#endif
#ifndef TC_SHA1_PUBLIC_STREAM
#define TC_SHA1_PUBLIC_STREAM TC_SHA1_PUBLIC
#endif
#if (TC_SHA1_PUBLIC || TC_SHA1_PUBLIC_ONESHOT || TC_SHA1_PUBLIC_STREAM) && !TC_ENABLE_SHA1
#error "Public SHA-1 requires its engine"
#endif
#ifndef TC_SHA224_PUBLIC
#define TC_SHA224_PUBLIC TC_ENABLE_SHA224
#endif
#ifndef TC_SHA224_PUBLIC_ONESHOT
#define TC_SHA224_PUBLIC_ONESHOT TC_SHA224_PUBLIC
#endif
#ifndef TC_SHA224_PUBLIC_STREAM
#define TC_SHA224_PUBLIC_STREAM TC_SHA224_PUBLIC
#endif
#if (TC_SHA224_PUBLIC || TC_SHA224_PUBLIC_ONESHOT || TC_SHA224_PUBLIC_STREAM) && !TC_ENABLE_SHA224
#error "Public SHA-224 requires its engine"
#endif
#ifndef TC_SHA256_PUBLIC
#define TC_SHA256_PUBLIC TC_ENABLE_SHA256
#endif
#ifndef TC_SHA256_PUBLIC_ONESHOT
#define TC_SHA256_PUBLIC_ONESHOT TC_SHA256_PUBLIC
#endif
#ifndef TC_SHA256_PUBLIC_STREAM
#define TC_SHA256_PUBLIC_STREAM TC_SHA256_PUBLIC
#endif
#if (TC_SHA256_PUBLIC || TC_SHA256_PUBLIC_ONESHOT || TC_SHA256_PUBLIC_STREAM) && !TC_ENABLE_SHA256
#error "Public SHA-256 requires its engine"
#endif
#ifndef TC_SHA384_PUBLIC
#define TC_SHA384_PUBLIC TC_ENABLE_SHA384
#endif
#ifndef TC_SHA384_PUBLIC_ONESHOT
#define TC_SHA384_PUBLIC_ONESHOT TC_SHA384_PUBLIC
#endif
#ifndef TC_SHA384_PUBLIC_STREAM
#define TC_SHA384_PUBLIC_STREAM TC_SHA384_PUBLIC
#endif
#if (TC_SHA384_PUBLIC || TC_SHA384_PUBLIC_ONESHOT || TC_SHA384_PUBLIC_STREAM) && !TC_ENABLE_SHA384
#error "Public SHA-384 requires its engine"
#endif
#ifndef TC_SHA512_PUBLIC
#define TC_SHA512_PUBLIC TC_ENABLE_SHA512
#endif
#ifndef TC_SHA512_PUBLIC_ONESHOT
#define TC_SHA512_PUBLIC_ONESHOT TC_SHA512_PUBLIC
#endif
#ifndef TC_SHA512_PUBLIC_STREAM
#define TC_SHA512_PUBLIC_STREAM TC_SHA512_PUBLIC
#endif
#if (TC_SHA512_PUBLIC || TC_SHA512_PUBLIC_ONESHOT || TC_SHA512_PUBLIC_STREAM) && !TC_ENABLE_SHA512
#error "Public SHA-512 requires its engine"
#endif
#ifndef TC_ENABLE_HMAC
#define TC_ENABLE_HMAC TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
/* The aggregate setting supplies the default for each generation form. */
#ifndef TC_HMAC_SHA1_GENERATE
#define TC_HMAC_SHA1_GENERATE TC_ENABLE_SHA1
#endif
#ifndef TC_HMAC_SHA1_GENERATE_ONESHOT
#define TC_HMAC_SHA1_GENERATE_ONESHOT TC_HMAC_SHA1_GENERATE
#endif
#ifndef TC_HMAC_SHA1_GENERATE_STREAM
#define TC_HMAC_SHA1_GENERATE_STREAM TC_HMAC_SHA1_GENERATE
#endif
#ifndef TC_HMAC_SHA1_VERIFY
#define TC_HMAC_SHA1_VERIFY TC_ENABLE_SHA1
#endif
#ifndef TC_HMAC_SHA224_GENERATE
#define TC_HMAC_SHA224_GENERATE TC_ENABLE_SHA224
#endif
#ifndef TC_HMAC_SHA224_GENERATE_ONESHOT
#define TC_HMAC_SHA224_GENERATE_ONESHOT TC_HMAC_SHA224_GENERATE
#endif
#ifndef TC_HMAC_SHA224_GENERATE_STREAM
#define TC_HMAC_SHA224_GENERATE_STREAM TC_HMAC_SHA224_GENERATE
#endif
#ifndef TC_HMAC_SHA224_VERIFY
#define TC_HMAC_SHA224_VERIFY TC_ENABLE_SHA224
#endif
#ifndef TC_HMAC_SHA256_GENERATE
#define TC_HMAC_SHA256_GENERATE TC_ENABLE_SHA256
#endif
#ifndef TC_HMAC_SHA256_GENERATE_ONESHOT
#define TC_HMAC_SHA256_GENERATE_ONESHOT TC_HMAC_SHA256_GENERATE
#endif
#ifndef TC_HMAC_SHA256_GENERATE_STREAM
#define TC_HMAC_SHA256_GENERATE_STREAM TC_HMAC_SHA256_GENERATE
#endif
#ifndef TC_HMAC_SHA256_VERIFY
#define TC_HMAC_SHA256_VERIFY TC_ENABLE_SHA256
#endif
#ifndef TC_HMAC_SHA384_GENERATE
#define TC_HMAC_SHA384_GENERATE TC_ENABLE_SHA384
#endif
#ifndef TC_HMAC_SHA384_GENERATE_ONESHOT
#define TC_HMAC_SHA384_GENERATE_ONESHOT TC_HMAC_SHA384_GENERATE
#endif
#ifndef TC_HMAC_SHA384_GENERATE_STREAM
#define TC_HMAC_SHA384_GENERATE_STREAM TC_HMAC_SHA384_GENERATE
#endif
#ifndef TC_HMAC_SHA384_VERIFY
#define TC_HMAC_SHA384_VERIFY TC_ENABLE_SHA384
#endif
#ifndef TC_HMAC_SHA512_GENERATE
#define TC_HMAC_SHA512_GENERATE TC_ENABLE_SHA512
#endif
#ifndef TC_HMAC_SHA512_GENERATE_ONESHOT
#define TC_HMAC_SHA512_GENERATE_ONESHOT TC_HMAC_SHA512_GENERATE
#endif
#ifndef TC_HMAC_SHA512_GENERATE_STREAM
#define TC_HMAC_SHA512_GENERATE_STREAM TC_HMAC_SHA512_GENERATE
#endif
#ifndef TC_HMAC_SHA512_VERIFY
#define TC_HMAC_SHA512_VERIFY TC_ENABLE_SHA512
#endif
/* Public operations can be selected independently of shared HMAC consumers. */
#define TC_HMAC_CAN_GENERATE_ONESHOT(hash)                                                         \
  (TC_ENABLE_HMAC && TC_ENABLE_##hash && TC_HMAC_##hash##_GENERATE_ONESHOT)
#define TC_HMAC_CAN_GENERATE_STREAM(hash)                                                          \
  (TC_ENABLE_HMAC && TC_ENABLE_##hash && TC_HMAC_##hash##_GENERATE_STREAM)
#define TC_HMAC_CAN_GENERATE(hash)                                                                 \
  (TC_HMAC_CAN_GENERATE_ONESHOT(hash) || TC_HMAC_CAN_GENERATE_STREAM(hash))
#define TC_HMAC_CAN_VERIFY(hash) (TC_ENABLE_HMAC && TC_ENABLE_##hash && TC_HMAC_##hash##_VERIFY)
#ifndef TC_ENABLE_KMAC256
#define TC_ENABLE_KMAC256 TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_KMAC256_GENERATE
#define TC_KMAC256_GENERATE TC_ENABLE_KMAC256
#endif
#ifndef TC_KMAC256_GENERATE_ONESHOT
#define TC_KMAC256_GENERATE_ONESHOT TC_KMAC256_GENERATE
#endif
#ifndef TC_KMAC256_GENERATE_STREAM
#define TC_KMAC256_GENERATE_STREAM TC_KMAC256_GENERATE
#endif
#ifndef TC_KMAC256_VERIFY
#define TC_KMAC256_VERIFY TC_ENABLE_KMAC256
#endif
#define TC_KMAC256_CAN_GENERATE_ONESHOT (TC_ENABLE_KMAC256 && TC_KMAC256_GENERATE_ONESHOT)
#define TC_KMAC256_CAN_GENERATE_STREAM (TC_ENABLE_KMAC256 && TC_KMAC256_GENERATE_STREAM)
#define TC_KMAC256_CAN_GENERATE (TC_KMAC256_CAN_GENERATE_ONESHOT || TC_KMAC256_CAN_GENERATE_STREAM)
#define TC_KMAC256_CAN_VERIFY (TC_ENABLE_KMAC256 && TC_KMAC256_VERIFY)
#if TC_ENABLE_KMAC256 && !(TC_KMAC256_CAN_GENERATE || TC_KMAC256_CAN_VERIFY)
#error "KMAC256 requires generation or verification"
#endif
/* Keccak-f[1600] round schedule:
 *   TC_KMAC_KECCAK_MODE_COMPACT - LFSR round constants and computed rho and
 *     pi offsets (default)
 *   TC_KMAC_KECCAK_MODE_TABLE - round constants and offsets in read-only tables
 */
#define TC_KMAC_KECCAK_MODE_COMPACT 1
#define TC_KMAC_KECCAK_MODE_TABLE 2
#ifndef TC_KMAC_KECCAK_MODE
#define TC_KMAC_KECCAK_MODE TC_KMAC_KECCAK_MODE_COMPACT
#endif
#if TC_ENABLE_AES != 0 && TC_ENABLE_AES != 1
#error "TC_ENABLE_AES must be 0 or 1"
#endif
#if TC_ENABLE_DES != 0 && TC_ENABLE_DES != 1
#error "TC_ENABLE_DES must be 0 or 1"
#endif
#if TC_ENABLE_SHA1 != 0 && TC_ENABLE_SHA1 != 1
#error "TC_ENABLE_SHA1 must be 0 or 1"
#endif
#if TC_ENABLE_SHA224 != 0 && TC_ENABLE_SHA224 != 1
#error "TC_ENABLE_SHA224 must be 0 or 1"
#endif
#if TC_ENABLE_SHA256 != 0 && TC_ENABLE_SHA256 != 1
#error "TC_ENABLE_SHA256 must be 0 or 1"
#endif
#if TC_ENABLE_SHA384 != 0 && TC_ENABLE_SHA384 != 1
#error "TC_ENABLE_SHA384 must be 0 or 1"
#endif
#if TC_ENABLE_SHA512 != 0 && TC_ENABLE_SHA512 != 1
#error "TC_ENABLE_SHA512 must be 0 or 1"
#endif
#if TC_ENABLE_HMAC != 0 && TC_ENABLE_HMAC != 1
#error "TC_ENABLE_HMAC must be 0 or 1"
#endif
#if TC_ENABLE_KMAC256 != 0 && TC_ENABLE_KMAC256 != 1
#error "TC_ENABLE_KMAC256 must be 0 or 1"
#endif
#if TC_KMAC_KECCAK_MODE != TC_KMAC_KECCAK_MODE_COMPACT &&                                          \
    TC_KMAC_KECCAK_MODE != TC_KMAC_KECCAK_MODE_TABLE
#error "TC_KMAC_KECCAK_MODE must be TC_KMAC_KECCAK_MODE_COMPACT or TC_KMAC_KECCAK_MODE_TABLE"
#endif
#if TC_ENABLE_HMAC && !(TC_ENABLE_SHA1 || TC_ENABLE_SHA224 || TC_ENABLE_SHA256 ||                  \
                        TC_ENABLE_SHA384 || TC_ENABLE_SHA512)
#error "HMAC requires an enabled SHA algorithm"
#endif
#define TC_HMAC_MISSING_SHA(bits)                                                                  \
  (!TC_ENABLE_SHA##bits && (TC_HMAC_SHA##bits##_GENERATE_ONESHOT ||                                \
                            TC_HMAC_SHA##bits##_GENERATE_STREAM || TC_HMAC_SHA##bits##_VERIFY))
#if TC_ENABLE_HMAC &&                                                                              \
    (TC_HMAC_MISSING_SHA(1) || TC_HMAC_MISSING_SHA(224) || TC_HMAC_MISSING_SHA(256) ||             \
     TC_HMAC_MISSING_SHA(384) || TC_HMAC_MISSING_SHA(512))
#error "Selected HMAC operations require their matching SHA algorithm"
#endif
#undef TC_HMAC_MISSING_SHA

#endif
